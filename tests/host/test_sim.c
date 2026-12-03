#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "sim.h"
static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("  FAIL %s:%d %s\n", __func__, __LINE__, #c); } } while (0)
#define NEAR(a,b,e) (fabs((a)-(b)) < (e))
static const Wall wall_ahead[] = { { 3, -5, 3, 5 } };
static const Wall post_at_30deg[] = { { 2*0.8660254, 1, 2*0.8660254+0.001, 1 } };
static Sim with(const Wall *w, int n) { Sim s = { .walls = w, .n_walls = n }; return s; }
static void straight_drive(void) {
    Sim s = with(NULL, 0); for (int i = 0; i < 500; i++) sim_step(&s, 1, 0, 0.02);
    CHECK(NEAR(s.v, 1, 1e-9)); CHECK(NEAR(s.x, 10 - 0.25, 0.03)); CHECK(NEAR(s.y, 0, 1e-9));
}
static void turns_clockwise(void) {
    Sim s = with(NULL, 0); for (int i = 0; i < 100; i++) sim_step(&s, 0, 1, 0.02);
    CHECK(s.heading > 1.7 && s.heading < 2.0); CHECK(NEAR(s.x, 0, 1e-9));
}
static void wall_range_is_from_body_edge(void) {
    Sim s = with(wall_ahead, 1); double r[8]; sim_ranges(&s, r);
    CHECK(NEAR(r[0], 3 - CHAIR_RADIUS, 1e-6)); CHECK(NEAR(r[4], SIM_RANGE_MAX, 1e-9));
    s.heading = M_PI; sim_ranges(&s, r); CHECK(NEAR(r[4], 3 - CHAIR_RADIUS, 1e-6));
    s.heading = M_PI / 2; sim_ranges(&s, r); CHECK(NEAR(r[6], 3 - CHAIR_RADIUS, 1e-6));
}
static void cone_sees_thin_post(void) {      /* 30 degrees right: sector 1 */
    Sim s = with(post_at_30deg, 1); double r[8]; sim_ranges(&s, r);
    CHECK(NEAR(r[1], 2 - CHAIR_RADIUS, 0.01)); CHECK(NEAR(r[0], SIM_RANGE_MAX, 1e-9));
}
static void collision_is_flagged_and_blocks(void) {
    Sim s = with(wall_ahead, 1); for (int i = 0; i < 400; i++) sim_step(&s, 1, 0, 0.02);
    CHECK(s.collided); CHECK(s.x <= 3 - CHAIR_RADIUS + 1e-6);
}
static void room_starts_clear(void) {
    Sim s; sim_init(&s); double r[8]; sim_ranges(&s, r);
    for (int i = 0; i < 8; i++) CHECK(r[i] > OBSTACLE_MARGIN);
}
/* Reckless driver, wild AI, sensor readings delayed by 100 ms, motor commands by one period. */
static void reckless_drive_hits_nothing(void) {
    double travelled = 0;
    for (int seed = 1; seed <= 20; seed++) {
        srand(seed); Sim sim; sim_init(&sim); SafetyState st = {0}; SafetyOut held = {0};
        double ring[6][8]; for (int i = 0; i < 6; i++) sim_ranges(&sim, ring[i]);
        SafetyIn in = { .now_ms = 1000 }; double v = 0, w = 0;
        for (int i = 0; i < 10000; i++) {
            if (i % 75 == 0) { v = 2.0*rand()/RAND_MAX - 1; w = 2.0*rand()/RAND_MAX - 1; }
            bool rest = i % 75 < 12;
            in.now_ms += 20; in.raw = (Command){ rest ? 0 : v, rest ? 0 : w, in.now_ms };
            in.ai = (Command){ rest ? 0 : 2.0*rand()/RAND_MAX - 1, 2.0*rand()/RAND_MAX - 1, in.now_ms };
            for (int k = 0; k < 8; k++) in.range_m[k] = ring[(i+1) % 6][k];
            in.sensor_t_ms = in.now_ms - 100;
            SafetyOut o = safety_step(&st, &in);
            sim_step(&sim, held.v, held.w, 0.02); held = o;
            travelled += fabs(sim.v) * 0.02;
            sim_ranges(&sim, ring[i % 6]);
        }
        CHECK(!sim.collided);
    }
    printf("  reckless drive: %.0f m\n", travelled); CHECK(travelled > 500);
}
int main(void) {
    straight_drive(); turns_clockwise(); wall_range_is_from_body_edge(); cone_sees_thin_post();
    collision_is_flagged_and_blocks(); room_starts_clear(); reckless_drive_hits_nothing();
    printf("sim: %d checks, %d failed\n", checks, failed); return failed != 0;
}
