/* Serves the screen and carries the joystick. Untrusted: it can ask, never command. */
#include "common.h"
#include "chair_ipc.h"
#include "ws.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define PORT 8080
#define CLIENTS 24
#define IN_MAX 4096
#define IDLE_MS 5000
#define FRAME_MS 50
#define HANDOVER_MS 200   /* longer than INPUT_STALE_MS, so a new driver always starts from a stop */
#define ROOT "/proc/boot/panel/"

typedef struct { int fd; bool ws, dead; uint64_t since; unsigned id; size_t n; unsigned char in[IN_MAX]; } Client;
static Client clients[CLIENTS];
static unsigned last_id, driver_id;
static uint64_t driver_since;

/* Talking to other programs can stall if one is frozen, so a second thread does it. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static StickMsg stick;
static bool stick_new;
static char demo_todo, world_todo;
static MotorStatus motor;
static SafetyStatus safety;
static WorldStatus world;
static DemoStatus demo;
static uint64_t motor_t, safety_t, world_t;

static void *ask_safety(void *arg) {
    int fd = -1;
    SafetyStatus s;
    for (;; delay(25)) if (!fetch_from(&fd, SAFETY_STATUS_PATH, &s, sizeof s, 50)) {
        pthread_mutex_lock(&lock); safety = s; safety_t = now_ms(); pthread_mutex_unlock(&lock);
    }
    return arg;
}
static void *ask_motor(void *arg) {
    int fd = -1;
    MotorStatus m;
    for (;; delay(20)) if (!fetch_from(&fd, MOTOR_STATUS_PATH, &m, sizeof m, 50)) {
        pthread_mutex_lock(&lock); motor = m; motor_t = now_ms(); pthread_mutex_unlock(&lock);
    }
    return arg;
}
static void *ask_world(void *arg) {
    int fd = -1, wfd = -1;
    WorldStatus w;
    for (;; delay(20)) {
        pthread_mutex_lock(&lock); char c = world_todo; world_todo = 0; pthread_mutex_unlock(&lock);
        if (c) send_to(&wfd, WORLD_PATH, &c, 1, 100);
        if (!fetch_from(&fd, WORLD_PATH, &w, sizeof w, 50)) {
            pthread_mutex_lock(&lock); world = w; world_t = now_ms(); pthread_mutex_unlock(&lock);
        }
    }
    return arg;
}
static void *ask_guardian(void *arg) {
    int fd = -1, wfd = -1;
    DemoStatus d;
    for (;; delay(20)) {
        pthread_mutex_lock(&lock); char c = demo_todo; demo_todo = 0; pthread_mutex_unlock(&lock);
        if (c) send_to(&wfd, DEMO_PATH, &c, 1, 100);
        if (!fetch_from(&fd, DEMO_PATH, &d, sizeof d, 50)) {
            pthread_mutex_lock(&lock); demo = d; pthread_mutex_unlock(&lock);
        }
    }
    return arg;
}
/* Each browser message is passed on once. Nothing repeats an old one. */
static void *send_stick(void *arg) {
    int fd = -1;
    for (;; delay(5)) {
        pthread_mutex_lock(&lock); bool go = stick_new; StickMsg m = stick; stick_new = false; pthread_mutex_unlock(&lock);
        if (go) send_to(&fd, JOYSTICK_PATH, &m, sizeof m, 50);
    }
    return arg;
}

static void drop(Client *c) { if (c->fd >= 0) close(c->fd); c->fd = -1; c->n = 0; c->ws = c->dead = false; }

/* Never waits: a browser that cannot keep up is dropped. */
static void put(Client *c, const void *p, size_t n) { if (!c->dead && send(c->fd, p, n, MSG_DONTWAIT) != (ssize_t)n) c->dead = true; }

static void refuse(Client *c, int code) {
    char b[128];
    int n = snprintf(b, sizeof b, "HTTP/1.1 %d No\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", code);
    put(c, b, (size_t)n);
    c->dead = true;
}

static void serve_file(Client *c, const char *name) {
    static const char *types[][2] = { { ".html", "text/html; charset=utf-8" }, { ".js", "text/javascript" }, { ".css", "text/css" }, { ".svg", "image/svg+xml" }, { ".woff2", "font/woff2" }, { ".ttf", "font/ttf" } };
    char path[128], head[512];
    const char *type = NULL, *dot = strrchr(name, '.');
    if (!*name) { name = "index.html"; dot = ".html"; }
    for (int i = 0; dot && i < 6; i++) if (!strcmp(dot, types[i][0])) type = types[i][1];
    for (const char *p = name; *p; p++) if (!strchr("abcdefghijklmnopqrstuvwxyz0123456789-.", *p)) type = NULL;
    if (!type || strstr(name, "..") || strlen(name) > 60) { refuse(c, 404); return; }
    snprintf(path, sizeof path, ROOT "%s", name);
    int f = open(path, O_RDONLY);
    struct stat st;
    if (f < 0 || fstat(f, &st) || st.st_size > 2000000) { if (f >= 0) close(f); refuse(c, 404); return; }
    int n = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\nConnection: close\r\nCache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'self'; connect-src 'self' ws:; frame-ancestors 'none'\r\n\r\n", type, (long)st.st_size);
    put(c, head, (size_t)n);
    /* Files are small. A short wait is allowed here so a whole file can go out. */
    char b[8192];
    struct timeval tv = { 0, 200000 };
    setsockopt(c->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    for (ssize_t r; !c->dead && (r = read(f, b, sizeof b)) > 0; )
        for (ssize_t o = 0, s; o < r; o += s) if ((s = send(c->fd, b + o, (size_t)(r - o), 0)) <= 0) { c->dead = true; break; }
    close(f);
    c->dead = true;
}

static bool header(const char *req, const char *name, char *out, size_t max) {
    for (const char *p = strstr(req, "\r\n"); p && p[2] != '\r'; p = strstr(p + 2, "\r\n")) {
        size_t n = strlen(name);
        if (strncasecmp(p + 2, name, n) || p[2 + n] != ':') continue;
        const char *v = p + 3 + n;
        while (*v == ' ') v++;
        size_t len = strcspn(v, "\r\n");
        if (len >= max) return false;
        memcpy(out, v, len);
        out[len] = 0;
        return true;
    }
    return false;
}

static void on_request(Client *c) {
    char *req = (char *)c->in, key[64], host[128], origin[160], version[8], want[160], accept[29], b[256];
    char *end = strstr(req, "\r\n\r\n");
    if (!end) { if (c->n >= IN_MAX - 1) c->dead = true; return; }
    if (strncmp(req, "GET /", 5)) { refuse(c, 405); return; }
    char *space = strchr(req + 5, ' ');
    if (!space || space > end) { refuse(c, 400); return; }
    if (strncmp(req + 5, "ws ", 3)) { *space = 0; serve_file(c, req + 5); return; }
    if (!header(req, "Sec-WebSocket-Key", key, sizeof key) || strlen(key) != 24 || !header(req, "Host", host, sizeof host) ||
        !header(req, "Origin", origin, sizeof origin) || !header(req, "Sec-WebSocket-Version", version, sizeof version) || strcmp(version, "13")) { refuse(c, 400); return; }
    snprintf(want, sizeof want, "http://%s", host);
    bool here = !strncasecmp(host, "localhost:", 10) || !strncmp(host, "127.0.0.1:", 10);   /* not a website pointed at this computer */
    if (!here || strcasecmp(want, origin)) { refuse(c, 403); return; }   /* only our own page may connect */
    ws_accept(key, accept);
    int n = snprintf(b, sizeof b, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", accept);
    put(c, b, (size_t)n);
    c->ws = true;
    c->id = ++last_id;
    c->n = 0;
}

static Client *driver(void) {
    Client *best = NULL;
    for (int i = 0; i < CLIENTS; i++) if (clients[i].fd >= 0 && clients[i].ws && !clients[i].dead && (!best || clients[i].id < best->id)) best = &clients[i];
    if (best && best->id != driver_id) { driver_id = best->id; driver_since = now_ms(); }
    return best;
}

static void on_text(Client *c, const char *t) {
    double v, w;
    char extra, x;
    if (c != driver() || now_ms() - driver_since < HANDOVER_MS) return;
    pthread_mutex_lock(&lock);
    if (sscanf(t, "j %lf %lf %c", &v, &w, &extra) == 2) { stick = (StickMsg){ v, w }; stick_new = true; }   /* safety judges the values */
    else if (sscanf(t, "d %c%c", &x, &extra) == 1) demo_todo = x;
    else if (!strcmp(t, "t") || !strcmp(t, "r")) world_todo = t[0];
    pthread_mutex_unlock(&lock);
}

static void on_input(Client *c) {
    ssize_t r = recv(c->fd, c->in + c->n, IN_MAX - 1 - c->n, MSG_DONTWAIT);
    if (r <= 0) { if (r == 0 || errno != EAGAIN) c->dead = true; return; }
    c->n += (size_t)r;
    c->in[c->n] = 0;
    if (!c->ws) { on_request(c); return; }
    char text[WS_TEXT_MAX + 1];
    for (int used, len; c->n && (used = ws_parse(c->in, c->n, text, &len)) != 0; ) {
        if (used < 0) { c->dead = true; return; }
        memmove(c->in, c->in + used, c->n -= (size_t)used);
        if (len >= 0) on_text(c, text);
    }
}

static const char *num(double x) {
    static char b[16][32];
    static int i;
    i = (i + 1) % 16;
    if (isfinite(x)) snprintf(b[i], sizeof b[i], "%.4g", x); else strcpy(b[i], "null");
    return b[i];
}

static void broadcast(void) {
    static const char *names[P_COUNT] = { "motor", "safety", "world", "intent", "panel" };
    char j[2048];
    size_t n = 0;
#define ADD(...) do { if (n < sizeof j) n += (size_t)snprintf(j + n, sizeof j - n, __VA_ARGS__); } while (0)
    pthread_mutex_lock(&lock);
    uint64_t t = now_ms();
    bool motor_ok = motor_t && t - motor_t < 300, safety_ok = safety_t && t - safety_t < 300;
    ADD("\"motor\":{\"ok\":%s,\"v\":%s,\"w\":%s,\"left\":%d,\"granted\":%u,\"expired\":%u},", motor_ok ? "true" : "false",
        num(motor_ok ? motor.v : 0), num(motor_ok ? motor.w : 0), motor_ok ? (int)motor.left_ms : 0, (unsigned)motor.granted, (unsigned)motor.expired);
    ADD("\"safety\":%s,\"reason\":%d,\"cause\":%d,\"side\":%d,\"raw\":[%s,%s],", safety_ok ? "true" : "false", safety_ok ? (int)safety.out.reason : -1, safety_ok ? (int)safety.cause : -1, safety_ok ? safety.cause_side : 0, num(safety.raw.v), num(safety.raw.w));
    ADD("\"ai\":[%s,%s],\"aiAge\":%d,\"range\":[", num(safety.ai.v), num(safety.ai.w), (int)safety.ai_age_ms);
    for (int i = 0; i < RANGE_SECTORS; i++) ADD("%s%s", i ? "," : "", num(safety.range_m[i]));
    ADD("],\"world\":{\"ok\":%s,\"x\":%s,\"y\":%s,\"h\":%s,\"v\":%s,\"tilt\":%s,\"hit\":%s},", world_t && t - world_t < 300 ? "true" : "false",
        num(world.x), num(world.y), num(world.heading), num(world.v), num(world.tilt_deg), world.collided ? "true" : "false");
    ADD("\"breakin\":{\"tries\":%d,\"errno\":%d},\"kids\":{", (int)demo.break_in_tries, (int)demo.break_in_errno);
    for (int i = 0; i < P_COUNT; i++) ADD("%s\"%s\":{\"up\":%s,\"restarts\":%u,\"gaveUp\":%s}", i ? "," : "", names[i], demo.pid[i] ? "true" : "false", (unsigned)demo.restarts[i], demo.gave_up[i] ? "true" : "false");
    ADD("}}");
    pthread_mutex_unlock(&lock);
    if (n >= sizeof j) return;
    Client *d = driver();
    for (int i = 0; i < CLIENTS; i++) {
        Client *c = &clients[i];
        if (c->fd < 0 || !c->ws || c->dead) continue;
        unsigned char f[2200];
        int body = snprintf((char *)f + 4, sizeof f - 4, "{\"driver\":%s,%s", c == d ? "true" : "false", j);
        f[0] = 0x81; f[1] = 126; f[2] = (unsigned char)(body >> 8); f[3] = (unsigned char)body;
        put(c, f, (size_t)body + 4);
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    for (int i = 0; i < CLIENTS; i++) clients[i].fd = -1;
    int s = -1, one = 1;
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_ANY) };
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) die("socket");
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 16)) die("port 8080");
    void *(*jobs[])(void *) = { ask_safety, ask_motor, ask_world, ask_guardian, send_stick };
    for (int i = 0; i < 5; i++) { pthread_t id; if (pthread_create(&id, NULL, jobs[i], NULL)) die("thread"); }
    for (uint64_t next = 0;;) {
        struct pollfd p[CLIENTS + 1];
        int who[CLIENTS + 1], n = 0, spare = -1;
        uint64_t t = now_ms();
        for (int i = 0; i < CLIENTS; i++) {
            Client *c = &clients[i];
            if (c->fd >= 0 && (c->dead || (!c->ws && t - c->since > IDLE_MS))) drop(c);
            if (c->fd < 0) { spare = i; continue; }
            who[n] = i; p[n++] = (struct pollfd){ .fd = c->fd, .events = POLLIN };
        }
        /* Full: the oldest connection that never finished a request makes way. */
        if (spare < 0) {
            for (int i = 0; i < CLIENTS; i++) if (!clients[i].ws && (spare < 0 || clients[i].since < clients[spare].since)) spare = i;
            if (spare >= 0) { drop(&clients[spare]); continue; }
        }
        if (t >= next) { broadcast(); next = t + FRAME_MS; }
        if (spare >= 0) { who[n] = -1; p[n++] = (struct pollfd){ .fd = s, .events = POLLIN }; }
        if (poll(p, (nfds_t)n, (int)(next > t ? next - t : 0)) <= 0) continue;
        for (int i = 0; i < n; i++) {
            if (!p[i].revents) continue;
            if (who[i] >= 0) { on_input(&clients[who[i]]); continue; }
            int fd = accept(s, NULL, NULL);
            if (fd < 0) continue;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            clients[spare] = (Client){ .fd = fd, .since = now_ms() };
        }
    }
}
