/* Starts every program with its own user, priority and security type. Restarts what dies or hangs.
   Five failures within ten seconds and it stops trying: staying stopped is the safe state.
   Options: -d allows the demo faults, -n does not start the panel. */
#include "common.h"
#include "chair_ipc.h"
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <secpol/secpol.h>
#include <sys/procmgr.h>
#include <sys/wait.h>
#include <unistd.h>

#define LIMIT 5
#define LIMIT_WINDOW_MS 10000
#define HANG_MS 600
#define START_GRACE_MS 1500

typedef struct { const char *path, *type; int uid, prio; bool wanted; uint64_t started, fails[LIMIT]; int n; } Child;
static Child kids[P_COUNT] = {
    [P_MOTOR]  = { "/proc/boot/motor",  "motor_t",  UID_MOTOR,  PRIO_MOTOR,  true, 0, {0}, 0 },
    [P_SAFETY] = { "/proc/boot/safety", "safety_t", UID_SAFETY, PRIO_SAFETY, true, 0, {0}, 0 },
    [P_WORLD]  = { "/proc/boot/world",  "world_t",  UID_WORLD,  PRIO_WORLD,  true, 0, {0}, 0 },
    [P_INTENT] = { "/proc/boot/intent", "intent_t", UID_INTENT, PRIO_INTENT, true, 0, {0}, 0 },
    [P_PANEL]  = { "/proc/boot/panel_app", "panel_t",  UID_PANEL,  PRIO_PANEL,  true, 0, {0}, 0 },
};
static DemoStatus demo = { .break_in_errno = -1 };
static pid_t break_in_pid;
static bool demo_allowed;

static pid_t launch(const char *path, const char *type, int uid, int prio) {
    posix_spawnattr_t a;
    struct sched_param sp = { .sched_priority = prio };
    char *argv[] = { (char *)path, NULL };
    char *envp[] = { "PATH=/proc/boot", "LD_LIBRARY_PATH=/proc/boot", NULL };
    pid_t pid = 0;
    uint32_t flags = POSIX_SPAWN_SETSCHEDULER | POSIX_SPAWN_SETSCHEDPARAM | POSIX_SPAWN_SETCRED;
    posix_spawnattr_init(&a);
    posix_spawnattr_setschedpolicy(&a, SCHED_FIFO);
    posix_spawnattr_setschedparam(&a, &sp);
    posix_spawnattr_setcred(&a, uid, uid);
    uint32_t id = secpol_get_type_id(NULL, type);
    if (id != SECPOL_INVALID_TYPE) { posix_spawnattr_settypeid(&a, id); flags |= POSIX_SPAWN_SETTYPEID; }
    posix_spawnattr_setxflags(&a, flags);
    int e = posix_spawn(&pid, path, NULL, &a, argv, envp);
    posix_spawnattr_destroy(&a);
    if (e) { printf("guardian: cannot start %s: %s\n", path, strerror(e)); return 0; }
    return pid;
}

static void start(int i) {
    kids[i].started = now_ms();
    demo.pid[i] = launch(kids[i].path, kids[i].type, kids[i].uid, kids[i].prio);
}

static void failed(int i) {
    Child *k = &kids[i];
    uint64_t t = now_ms();
    demo.pid[i] = 0;
    if (k->n == LIMIT && t - k->fails[0] < LIMIT_WINDOW_MS) { demo.gave_up[i] = 1; return; }
    if (k->n == LIMIT) memmove(k->fails, k->fails + 1, sizeof k->fails - sizeof k->fails[0]), k->n--;
    k->fails[k->n++] = t;
    demo.restarts[i]++;
    start(i);
}

static int on_death(message_context_t *ctp, int code, unsigned flags, void *handle) {
    (void)ctp; (void)code; (void)flags; (void)handle;
    int st;
    for (pid_t pid; (pid = waitpid(-1, &st, WNOHANG)) > 0; ) {
        if (pid == break_in_pid) {
            demo.break_in_errno = WIFEXITED(st) ? WEXITSTATUS(st) : EFAULT;
            break_in_pid = 0;
        }
        for (int i = 0; i < P_COUNT; i++) if (demo.pid[i] == pid) failed(i);
    }
    return 0;
}

/* Asking a frozen program for its status can wait forever, so only these threads ask.
   The main thread just looks at how old the last answer is, and can always kill. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static MotorStatus motor_said;
static SafetyStatus safety_said;
static uint64_t motor_said_ms, safety_said_ms;

static void *ask_motor(void *arg) {
    int fd = -1;
    MotorStatus m;
    for (;; delay(50)) if (fetch_from(&fd, MOTOR_STATUS_PATH, &m, sizeof m, 50) == 0) {
        pthread_mutex_lock(&lock); motor_said = m; motor_said_ms = now_ms(); pthread_mutex_unlock(&lock);
    }
    return arg;
}
static void *ask_safety(void *arg) {
    int fd = -1;
    SafetyStatus s;
    for (;; delay(50)) if (fetch_from(&fd, SAFETY_STATUS_PATH, &s, sizeof s, 50) == 0) {
        pthread_mutex_lock(&lock); safety_said = s; safety_said_ms = now_ms(); pthread_mutex_unlock(&lock);
    }
    return arg;
}

static bool settled(int i) { return demo.pid[i] && now_ms() - kids[i].started > START_GRACE_MS; }
static bool too_old(int32_t age_ms) { return age_ms < 0 || age_ms > HANG_MS; }

static int on_check(message_context_t *ctp, int code, unsigned flags, void *handle) {
    pthread_mutex_lock(&lock);
    MotorStatus m = motor_said;
    SafetyStatus s = safety_said;
    uint64_t t = now_ms();
    bool motor_ok = motor_said_ms && t - motor_said_ms <= HANG_MS;
    bool safety_ok = safety_said_ms && t - safety_said_ms <= HANG_MS;
    pthread_mutex_unlock(&lock);
    if (settled(P_MOTOR)) {
        if (!motor_ok) kill(demo.pid[P_MOTOR], SIGKILL);
        else if (settled(P_SAFETY)) {
            if (!safety_ok || too_old(m.since_ms)) kill(demo.pid[P_SAFETY], SIGKILL);
            else {
                if (settled(P_WORLD) && too_old(s.sensor_age_ms)) kill(demo.pid[P_WORLD], SIGKILL);
                if (settled(P_INTENT) && too_old(s.ai_age_ms)) kill(demo.pid[P_INTENT], SIGKILL);
            }
        }
    }
    return on_death(ctp, code, flags, handle);
}

static int act(char c) {
    static const struct { char c; int who, sig; } faults[] = {
        { DEMO_KILL_AI, P_INTENT, SIGKILL },     { DEMO_HANG_AI, P_INTENT, SIGSTOP },
        { DEMO_ROGUE_AI, P_INTENT, SIGUSR1 },    { DEMO_KILL_SAFETY, P_SAFETY, SIGKILL },
        { DEMO_HANG_SAFETY, P_SAFETY, SIGSTOP }, { DEMO_KILL_WORLD, P_WORLD, SIGKILL },
        { DEMO_HANG_WORLD, P_WORLD, SIGSTOP },
        { DEMO_KILL_PANEL, P_PANEL, SIGKILL },   { DEMO_KILL_MOTOR, P_MOTOR, SIGKILL },
        { DEMO_HANG_MOTOR, P_MOTOR, SIGSTOP },
    };
    if (c == DEMO_BREAK_IN) {
        if (break_in_pid) return EBUSY;
        demo.break_in_tries++;
        demo.break_in_errno = -1;
        break_in_pid = launch("/proc/boot/breakin", "intent_t", UID_INTENT, PRIO_INTENT);
        return break_in_pid ? EOK : EIO;
    }
    for (unsigned i = 0; i < sizeof faults / sizeof faults[0]; i++) {
        if (faults[i].c != c) continue;
        int pid = demo.pid[faults[i].who];
        if (!pid) return ESRCH;
        return kill(pid, faults[i].sig) ? errno : EOK;
    }
    return EINVAL;
}

static int on_write(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb) {
    char c;
    int e = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (e == EOK) e = take_write(ctp, msg, &c, 1);
    if (e == EOK) e = demo_allowed ? act(c) : EPERM;
    if (e != EOK) return e;
    _IO_SET_WRITE_NBYTES(ctp, 1);
    return _RESMGR_NPARTS(0);
}

static int on_read(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb) {
    int e = iofunc_read_verify(ctp, msg, ocb, NULL);
    return e != EOK ? e : give_read(ctp, msg, &demo, sizeof demo);
}

int main(int argc, char **argv) {
    static iofunc_attr_t attr;
    for (int o; (o = getopt(argc, argv, "dn")) != -1; ) {
        if (o == 'd') demo_allowed = true;
        else if (o == 'n') kids[P_PANEL].wanted = false;
        else return 2;
    }
    dispatch_t *d = dispatch_create();
    if (!d) die("dispatch");
    attach_path(d, DEMO_PATH, &attr, 0644, UID_PANEL, on_write, on_read);
    int death = pulse_attach(d, MSG_FLAG_ALLOC_PULSE, 0, on_death, NULL);
    int check = pulse_attach(d, MSG_FLAG_ALLOC_PULSE, 0, on_check, NULL);
    int coid = message_connect(d, MSG_FLAG_SIDE_CHANNEL);
    if (death < 0 || check < 0 || coid < 0) die("pulse");
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, PRIO_GUARDIAN, death, 0);
    SIGEV_MAKE_UPDATEABLE(&ev);
    if (MsgRegisterEvent(&ev, SYSMGR_COID) < 0 || procmgr_event_notify_add(PROCMGR_EVENT_PROCESS_DEATH, &ev) < 0) die("death notice");
    for (int i = 0; i < P_COUNT; i++) if (kids[i].wanted) start(i);
    pthread_t id;
    if (pthread_create(&id, NULL, ask_motor, NULL) || pthread_create(&id, NULL, ask_safety, NULL)) die("thread");
    start_timer_pulse(coid, check, PRIO_GUARDIAN, 100);
    serve(d);
}
