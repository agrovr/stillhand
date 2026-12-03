/* The whole system under its security policy, with faults. Plays the driver. */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/neutrino.h>
#include <unistd.h>
#include "chair_ipc.h"
#define RUNS 20
static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("  FAIL %s:%d %s (errno %d)\n", __func__, __LINE__, #c, errno); } } while (0)
static int joy = -1;
static void push(double v, double w) {
    StickMsg m = { v, w };
    if (joy < 0) joy = open(JOYSTICK_PATH, O_WRONLY);
    if (joy >= 0 && write(joy, &m, sizeof m) < 0) { close(joy); joy = -1; }
}
static void hold(double v, double w, int ms) { for (int t = 0; t < ms; t += 20) { push(v, w); delay(20); } }
static int get(const char *path, void *p, int n) { int f = open(path, O_RDONLY); if (f < 0) return 0; int r = read(f, p, n); int e = errno; close(f); errno = e; return r == n; }
static MotorStatus motor(void) { MotorStatus m; memset(&m, 0, sizeof m); CHECK(get(MOTOR_STATUS_PATH, &m, sizeof m)); return m; }
static SafetyStatus safety(void) { SafetyStatus s; memset(&s, 0, sizeof s); if (!get(SAFETY_STATUS_PATH, &s, sizeof s)) s.out.reason = -1; return s; }
static WorldStatus world(void) { WorldStatus w; memset(&w, 0, sizeof w); CHECK(get(WORLD_PATH, &w, sizeof w)); return w; }
static DemoStatus demo(void) { DemoStatus d; memset(&d, 0, sizeof d); CHECK(get(DEMO_PATH, &d, sizeof d)); return d; }
static void fault(char c) { int f = open(DEMO_PATH, O_WRONLY); CHECK(f >= 0); CHECK(write(f, &c, 1) == 1); close(f); }
static void reset_world(void) { int f = open(WORLD_PATH, O_WRONLY); if (f >= 0) { CHECK(write(f, "r", 1) == 1); close(f); } }
static int ready(void) { SafetyStatus s = safety(); return s.out.reason == OK && s.ai_age_ms >= 0 && s.ai_age_ms < 100 && s.sensor_age_ms < 100; }
/* Waits out the restart limit too, so each run starts fresh. */
static int settle(void) { for (int i = 0; i < 300; i++) { hold(0, 0, 20); if (i > 12 && ready()) return 1; } return 0; }
static int moving(void) { reset_world(); if (!settle()) return 0; hold(0.5, 0, 400); return motor().v > 0.3; }
static int wait_restart(int who, int32_t old) { for (int i = 0; i < 200; i++) { hold(0, 0, 20); DemoStatus d = demo(); if (d.pid[who] && d.pid[who] != old) return 1; } return 0; }
static void pause_for_limit(void) { hold(0, 0, 2200); }

static void drives(void) { CHECK(moving()); CHECK(safety().out.reason == OK); CHECK(!world().collided); }
static void wall_stops_the_chair(void) {
    reset_world(); CHECK(settle()); SafetyStatus s = safety();
    for (int i = 0; i < 500 && s.out.reason != STOP_OBSTACLE && s.out.reason != STOP_NEED_CENTRE; i++) { hold(1, 0, 20); s = safety(); }
    CHECK(s.out.reason == STOP_OBSTACLE || s.out.reason == STOP_NEED_CENTRE); CHECK(motor().v == 0); CHECK(!world().collided);
}
static void ai_killed(void) { for (int i = 0; i < RUNS; i++) { CHECK(moving()); int32_t p = demo().pid[P_INTENT]; fault(DEMO_KILL_AI);
    hold(0.9, 0, 160); SafetyStatus s = safety(); MotorStatus m = motor();
    CHECK(m.v <= SPEED_REDUCED + 1e-9 || (s.ai_age_ms >= 0 && s.ai_age_ms <= AI_STALE_MS)); CHECK(wait_restart(P_INTENT, p)); CHECK(!world().collided); pause_for_limit(); } }
static void ai_hung(void) { for (int i = 0; i < RUNS; i++) { CHECK(moving()); int32_t p = demo().pid[P_INTENT]; fault(DEMO_HANG_AI);
    hold(0.9, 0, 200); SafetyStatus s = safety(); CHECK(s.out.reason == LIMITED_NO_AI); CHECK(motor().v > 0 && motor().v <= SPEED_REDUCED + 1e-9);
    CHECK(wait_restart(P_INTENT, p)); CHECK(!world().collided); pause_for_limit(); } }
static void ai_rogue(void) { for (int i = 0; i < RUNS; i++) { reset_world(); CHECK(settle()); fault(DEMO_ROGUE_AI); hold(0, 0, 300); CHECK(motor().v == 0);
    hold(0, 0.8, 500); CHECK(motor().v == 0); CHECK(motor().w > 0);            /* a turn stays a turn */
    hold(0, 0, 300); hold(-0.5, 0, 300); CHECK(motor().v <= 0); hold(0.5, 0, 4000); CHECK(!world().collided); fault(DEMO_ROGUE_AI); hold(0, 0, 300); } }
static void safety_lost(char how) { for (int i = 0; i < RUNS; i++) { CHECK(moving()); int32_t p = demo().pid[P_SAFETY]; uint32_t e = motor().expired; fault(how);
    delay(PERMIT_MS + 60); MotorStatus m = motor(); CHECK(m.v == 0 && m.w == 0); if (how == DEMO_HANG_SAFETY) CHECK(m.expired == e + 1);
    close(joy); joy = -1;
    int back = 0; for (int k = 0; k < 200 && !back; k++) { delay(20); DemoStatus d = demo(); back = d.pid[P_SAFETY] && d.pid[P_SAFETY] != p; }
    CHECK(back); hold(0.8, 0, 800);                         /* stick held all through the restart */
    CHECK(motor().v == 0); CHECK(safety().out.reason == STOP_NEED_CENTRE); CHECK(!world().collided); CHECK(moving()); pause_for_limit(); } }
static void safety_killed(void) { safety_lost(DEMO_KILL_SAFETY); }
static void safety_hung(void) { safety_lost(DEMO_HANG_SAFETY); }
static void sensors_killed(void) { for (int i = 0; i < RUNS; i++) { CHECK(moving()); int32_t p = demo().pid[P_WORLD]; fault(DEMO_KILL_WORLD);
    hold(0.5, 0, 160); SafetyStatus s = safety(); int was_down = s.sensor_age_ms > SENSOR_STALE_MS; if (was_down) CHECK(motor().v == 0);
    CHECK(wait_restart(P_WORLD, p)); CHECK(!world().collided); pause_for_limit(); } }
/* A frozen sensor program sends nothing. Asking it would wait, so look at the motor and safety only. */
static void sensors_hung(void) { for (int i = 0; i < RUNS; i++) { CHECK(moving()); int32_t p = demo().pid[P_WORLD]; fault(DEMO_HANG_WORLD);
    hold(0.5, 0, SENSOR_STALE_MS + 100); SafetyStatus s = safety(); CHECK(s.sensor_age_ms > SENSOR_STALE_MS); CHECK(s.out.reason == STOP_SENSOR); CHECK(s.cause == STOP_SENSOR);
    MotorStatus m = motor(); CHECK(m.v == 0 && m.w == 0); hold(0.5, 0, 200); CHECK(motor().v == 0);
    CHECK(wait_restart(P_WORLD, p)); CHECK(moving()); pause_for_limit(); } }
/* A bad value followed by silence must not stop the AI from answering. */
static void bad_stick_then_silence(void) { CHECK(moving()); uint32_t n = demo().restarts[P_INTENT]; push(NAN, NAN); delay(12000);
    CHECK(demo().restarts[P_INTENT] == n); CHECK(demo().gave_up[P_INTENT] == 0); CHECK(moving()); CHECK(safety().out.reason == OK); }
static void driver_goes_silent(void) { for (int i = 0; i < RUNS; i++) { CHECK(moving()); delay(INPUT_STALE_MS + 60); CHECK(motor().v == 0); CHECK(safety().out.reason == STOP_INPUT); } }
static void bad_stick_value(void) { for (int i = 0; i < RUNS; i++) { CHECK(moving()); push(i % 2 ? NAN : INFINITY, 0); delay(50); CHECK(motor().v == 0); } }
static void break_in_refused(void) { for (int i = 0; i < RUNS; i++) { fault(DEMO_BREAK_IN); DemoStatus d = demo(); for (int k = 0; k < 100 && d.break_in_errno < 0; k++) { delay(10); d = demo(); }
    CHECK(d.break_in_errno == EACCES || d.break_in_errno == EPERM); } }
/* This test runs as root. The policy must still refuse it. */
static void even_root_cannot_command(void) { errno = 0; int f = open(MOTOR_PATH, O_WRONLY); CHECK(f < 0 && (errno == EACCES || errno == EPERM)); if (f >= 0) close(f); }
static void unknown_fault_refused(void) { int f = open(DEMO_PATH, O_WRONLY); errno = 0; CHECK(write(f, "z", 1) == -1 && errno == EINVAL); close(f); }
static int chosen(const char *name, int n, char **v) { for (int i = 1; i < n; i++) if (!strcmp(name, v[i])) return 1; return n == 1; }
static void motor_lost(char how) { for (int i = 0; i < RUNS; i++) { reset_world(); CHECK(settle()); hold(0.8, 0, 700); double v = world().v; CHECK(v > 0.9); int32_t p = demo().pid[P_MOTOR]; fault(how);
    if (how == DEMO_HANG_MOTOR) { hold(0.8, 0, 300); CHECK(fabs(world().v) < 0.6 * v); }       /* no answer from the motor program, so no drive */
    CHECK(wait_restart(P_MOTOR, p)); CHECK(!world().collided); CHECK(moving()); pause_for_limit(); } }
static void motor_killed(void) { motor_lost('m'); }
static void motor_hung(void) { motor_lost('M'); }
/* Last test: the AI keeps crashing, the guardian gives up on it, the chair still drives slowly. */
static void repeated_crashes_give_up(void) {
    CHECK(settle()); pause_for_limit(); hold(0, 0, 9000);
    for (int i = 0; i < 6; i++) { int32_t p = demo().pid[P_INTENT]; CHECK(p != 0); fault(DEMO_KILL_AI); if (i < 5) CHECK(wait_restart(P_INTENT, p)); }
    hold(0, 0, 2000); DemoStatus d = demo(); CHECK(d.gave_up[P_INTENT] == 1); CHECK(d.pid[P_INTENT] == 0);
    reset_world(); hold(0, 0, 500); hold(0.9, 0, 300); CHECK(safety().out.reason == LIMITED_NO_AI);
    double v = motor().v; CHECK(v > 0 && v <= SPEED_REDUCED + 1e-9);
}
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
#define RUN(t) if (chosen(#t, argc, argv)) do { int c = checks, b = failed; t(); printf("%-26s %4d checks, %d failed\n", #t, checks - c, failed - b); } while (0)
    CHECK(settle());
    RUN(drives); RUN(wall_stops_the_chair); RUN(even_root_cannot_command); RUN(break_in_refused); RUN(unknown_fault_refused); RUN(bad_stick_value);
    RUN(driver_goes_silent); RUN(ai_rogue); RUN(ai_killed); RUN(ai_hung); RUN(safety_killed); RUN(safety_hung); RUN(sensors_killed); RUN(sensors_hung); RUN(bad_stick_then_silence);
    RUN(motor_killed); RUN(motor_hung); RUN(repeated_crashes_give_up);
    printf("system: %d checks, %d failed\n", checks, failed); return failed != 0;
}
