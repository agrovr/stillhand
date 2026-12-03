#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "chair.h"

static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("  FAIL %s:%d %s\n", __func__, __LINE__, #c); } } while (0)
#define NEAR(a,b) (fabs((a)-(b)) < 1e-6)

static SafetyState s;
static SafetyIn in;

static SafetyOut tick(void) {
    in.now_ms += CONTROL_PERIOD_MS;
    in.raw.t_ms = in.ai.t_ms = in.sensor_t_ms = in.now_ms;
    return safety_step(&s, &in);
}
static void cmd(double v, double w) { in.raw.v = in.ai.v = v; in.raw.w = in.ai.w = w; }
static SafetyOut ticks(int n) { SafetyOut o = {0}; while (n--) o = tick(); return o; }
static void fresh(void) {
    s = (SafetyState){0}; in = (SafetyIn){ .now_ms = 1000 };
    for (int i = 0; i < RANGE_SECTORS; i++) in.range_m[i] = 10;
}
static void armed(void) { fresh(); cmd(0,0); ticks(12); }
static bool still(SafetyOut o) { return o.v == 0 && o.w == 0; }

static void starts_in_need_centre(void) {
    fresh(); cmd(1,0); SafetyOut o = ticks(50);
    CHECK(still(o)); CHECK(o.reason == STOP_NEED_CENTRE);
    cmd(0,0); ticks(5); cmd(1,0); CHECK(still(tick()));   /* 100 ms is too short */
    cmd(0,0); ticks(12); cmd(1,0); CHECK(tick().v > 0);
}
static void drives_normally(void) {
    armed(); cmd(1,0); SafetyOut o = tick(); CHECK(NEAR(o.v, 1.5)); CHECK(o.reason == OK);
    cmd(0,1); o = ticks(14); CHECK(NEAR(o.w, 1.5)); CHECK(NEAR(o.v, 0));
}
static void bad_number_stops(void) {
    double bad[] = { NAN, INFINITY, -INFINITY, 1.01, -2 };
    for (int i = 0; i < 5; i++) {
        armed(); cmd(1,0); tick(); in.raw.v = bad[i];
        SafetyOut o = tick(); CHECK(still(o)); CHECK(o.reason == STOP_INPUT);
        armed(); cmd(1,0); tick(); in.raw.w = bad[i];
        CHECK(tick().reason == STOP_INPUT);
        armed(); cmd(0.8,0); tick(); in.ai.v = bad[i];     /* bad AI: slow, not stopped */
        o = tick(); CHECK(o.reason == LIMITED_NO_AI); CHECK(o.v > 0 && o.v <= 0.5 + 1e-9);
    }
}
static void stale_raw_stops(void) {
    armed(); cmd(1,0); tick(); in.now_ms += 20; in.ai.t_ms = in.sensor_t_ms = in.now_ms;
    in.raw.t_ms = in.now_ms - 100; CHECK(safety_step(&s,&in).v > 0);
    in.now_ms += 20; in.sensor_t_ms = in.now_ms; in.raw.t_ms = in.now_ms - 101;
    SafetyOut o = safety_step(&s,&in); CHECK(still(o)); CHECK(o.reason == STOP_INPUT);
}
static void future_time_stops(void) {
    armed(); cmd(1,0); tick(); in.now_ms += 20; in.sensor_t_ms = in.now_ms; in.raw.t_ms = in.now_ms + 1;
    CHECK(safety_step(&s,&in).reason == STOP_INPUT);
}
static void clock_going_back_stops(void) {
    armed(); cmd(1,0); tick(); in.now_ms -= 200; SafetyOut o = tick(); CHECK(still(o)); CHECK(o.reason == STOP_INPUT);
}
static void bad_sensor_stops(void) {
    double bad[] = { NAN, -0.1, INFINITY };
    for (int i = 0; i < 3; i++) { armed(); cmd(1,0); tick(); in.range_m[4] = bad[i];
        SafetyOut o = tick(); CHECK(still(o)); CHECK(o.reason == STOP_SENSOR); }
    armed(); cmd(1,0); tick(); in.now_ms += 20; in.raw.t_ms = in.ai.t_ms = in.now_ms;
    in.sensor_t_ms = in.now_ms - 101; CHECK(safety_step(&s,&in).reason == STOP_SENSOR);
}
static void tilt_10_stops(void) {
    armed(); cmd(1,0); in.tilt_deg = 9.9; CHECK(tick().v > 0);
    in.tilt_deg = 10; CHECK(tick().reason == STOP_TILT);
    armed(); in.tilt_deg = -10; CHECK(tick().reason == STOP_TILT);
    armed(); in.tilt_deg = NAN; CHECK(tick().reason == STOP_SENSOR);
}
static void speed_limit_leaves_margin(void) {
    for (double c = 0; c < 4; c += 0.01) {
        double v = safety_speed_limit(c);
        CHECK(v >= 0);
        if (v > 0) CHECK(v*REACTION_S + v*v/(2*BRAKE_PLANNED) + OBSTACLE_MARGIN <= c + 1e-9);
    }
    CHECK(safety_speed_limit(0.30) == 0);
    CHECK(safety_speed_limit(10) > SPEED_MAX);
}
static void obstacle_limits_then_stops(void) {
    int fwd[] = {7,0,1}, rev[] = {3,4,5};
    for (int i = 0; i < 3; i++) {
        armed(); in.range_m[fwd[i]] = 0.8; cmd(1,0); SafetyOut o = tick();
        CHECK(o.reason == LIMITED_OBSTACLE); CHECK(NEAR(o.v, safety_speed_limit(0.8)));
        in.range_m[fwd[i]] = 0.3; o = tick(); CHECK(still(o)); CHECK(o.reason == STOP_OBSTACLE);
        armed(); in.range_m[rev[i]] = 0.3; cmd(-1,0); CHECK(tick().reason == STOP_OBSTACLE);
        armed(); in.range_m[fwd[i]] = 0.3; cmd(-1,0); CHECK(tick().v < 0);   /* can back away */
    }
}
static void can_turn_beside_wall(void) {
    armed(); for (int i = 0; i < 8; i++) in.range_m[i] = 0.1;
    cmd(0,1); CHECK(tick().w > 0);
}
static void stale_ai_uses_raw_capped(void) {
    armed(); cmd(1,0); tick(); in.now_ms += 20; in.raw.t_ms = in.sensor_t_ms = in.now_ms;
    in.ai.t_ms = in.now_ms - 101; SafetyOut o = safety_step(&s,&in);
    CHECK(o.reason == LIMITED_NO_AI); CHECK(NEAR(o.v, 0.5));
}
static void ai_cannot_exceed_driver(void) {
    armed(); in.raw.v = 0.3; in.ai.v = 1; SafetyOut o = ticks(20); CHECK(o.v <= 0.3*1.5 + 1e-9);
    armed(); in.ai.v = 1; CHECK(still(ticks(20)));          /* driver asked for nothing */
}
static void ai_reversing_driver_is_ignored(void) {
    armed(); in.raw.v = 0.8; in.ai.v = -0.8; SafetyOut o = tick();
    CHECK(o.v > 0); CHECK(o.reason == LIMITED_NO_AI);
}
/* Forward and turning are judged separately: a turn must never become a drive. */
static void ai_cannot_turn_a_turn_into_a_drive(void) {
    armed(); in.raw.w = 0.8; in.ai.v = 1; in.ai.w = 0; SafetyOut o = ticks(20); CHECK(NEAR(o.v, 0)); CHECK(o.w > 0);
    armed(); in.raw.v = -0.3; in.raw.w = 0.9; in.ai.v = 0.2; in.ai.w = 1; o = ticks(20); CHECK(o.v <= 0); CHECK(o.w <= 0.9 * TURN_MAX + 1e-9);
    armed(); in.raw.v = 0.8; in.ai.v = 0.8; in.ai.w = 0.6; o = ticks(20); CHECK(NEAR(o.w, 0));
}
static void ai_stays_inside_what_the_hand_did(void) {
    double hv[RAW_HISTORY], hw[RAW_HISTORY];
    srand(9);
    for (int k = 0; k < 2000; k++) {
        armed();
        for (int i = 0; i < RAW_HISTORY; i++) { in.raw.v = hv[i] = 0.06 + 0.9 * rand() / RAND_MAX; in.raw.w = hw[i] = -0.9 + 1.8 * rand() / RAND_MAX;
            in.ai.v = -1 + 2.0 * rand() / RAND_MAX; in.ai.w = -1 + 2.0 * rand() / RAND_MAX; if (i < RAW_HISTORY - 1) tick(); }
        SafetyOut o = tick(); double a = 1, b = -1, c = 1, d = -1;
        for (int i = 0; i < RAW_HISTORY; i++) { a = fmin(a, hv[i]); b = fmax(b, hv[i]); c = fmin(c, hw[i]); d = fmax(d, hw[i]); }
        if (o.reason == OK) { CHECK(o.v >= a * SPEED_MAX - 1e-9 && o.v <= b * SPEED_MAX + 1e-9); CHECK(o.w >= c * TURN_MAX - 1e-9 && o.w <= d * TURN_MAX + 1e-9); }
    }
}
static void stop_says_which_side(void) {
    armed(); in.range_m[0] = in.range_m[4] = 0.2; cmd(1,0); CHECK(tick().side == 1);
    armed(); in.range_m[0] = in.range_m[4] = 0.2; cmd(-1,0); CHECK(tick().side == -1);
    armed(); cmd(1,0); CHECK(tick().side == 0);
}
static void ai_bridges_a_tremor_dip(void) {
    armed(); cmd(0.6,0); ticks(13); in.raw.v = 0.1; in.ai.v = 0.6;
    SafetyOut o = tick(); CHECK(o.reason == OK); CHECK(NEAR(o.v, 0.9));
}
static void release_stops(void) {
    armed(); cmd(1,0); ticks(13); in.raw.v = 0; in.ai.v = 1;
    SafetyOut o = ticks(6); CHECK(still(o)); CHECK(o.reason == OK);
}
static void stop_needs_centre(void) {
    armed(); cmd(1,0); tick(); in.tilt_deg = 15; tick(); in.tilt_deg = 0;
    SafetyOut o = ticks(50); CHECK(still(o)); CHECK(o.reason == STOP_NEED_CENTRE);
    cmd(0,0); ticks(12); cmd(1,0); CHECK(tick().v > 0);
}
static double rnd(double a, double b) { return a + (b-a)*rand()/RAND_MAX; }
static void random_100000_never_exceeds_limits(void) {
    srand(7); armed();
    for (int i = 0; i < 100000; i++) {
        if (i % 40 == 0) cmd(0,0); 
        if (i % 40 > 12) { in.raw.v = rnd(-1.1,1.1); in.raw.w = rnd(-1.1,1.1); in.ai.v = rnd(-1.5,1.5); in.ai.w = rnd(-1.5,1.5);
            if (rand()%50 == 0) in.ai.v = NAN;
            if (rand()%50 != 0) { if (fabs(in.raw.v)>1) in.raw.v = 0.9; if (fabs(in.raw.w)>1) in.raw.w = -0.9; } }
        for (int k = 0; k < 8; k++) in.range_m[k] = rnd(0,4);
        in.tilt_deg = rnd(-10.2,10.2);
        SafetyOut o = tick();
        CHECK(isfinite(o.v) && isfinite(o.w));
        CHECK(fabs(o.v) <= SPEED_MAX + 1e-9 && fabs(o.w) <= TURN_MAX + 1e-9);
        if (o.reason >= STOP_INPUT) CHECK(still(o));
        if (o.v > 0) CHECK(o.v <= safety_speed_limit(fmin(in.range_m[0], fmin(in.range_m[1], in.range_m[7]))) + 1e-9);
        if (o.v < 0) CHECK(-o.v <= safety_speed_limit(fmin(in.range_m[4], fmin(in.range_m[3], in.range_m[5]))) + 1e-9);
        if (o.reason == LIMITED_NO_AI) CHECK(fabs(o.v) <= SPEED_REDUCED + 1e-9);
        if (fabs(in.tilt_deg) >= TILT_STOP_DEG) CHECK(still(o));
    }
}
int main(void) {
    starts_in_need_centre(); drives_normally(); bad_number_stops(); stale_raw_stops(); future_time_stops();
    clock_going_back_stops(); bad_sensor_stops(); tilt_10_stops(); speed_limit_leaves_margin();
    obstacle_limits_then_stops(); can_turn_beside_wall(); stale_ai_uses_raw_capped(); ai_cannot_exceed_driver();
    ai_reversing_driver_is_ignored(); ai_bridges_a_tremor_dip(); ai_cannot_turn_a_turn_into_a_drive(); ai_stays_inside_what_the_hand_did(); stop_says_which_side(); release_stops(); stop_needs_centre();
    random_100000_never_exceeds_limits();
    printf("safety: %d checks, %d failed\n", checks, failed);
    return failed != 0;
}
