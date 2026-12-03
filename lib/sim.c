#include "sim.h"
#include <math.h>

/* A living room, kitchen doorway and table, 8 m by 6 m. */
const Wall SIM_ROOM[] = {
    { 0, 0, 8, 0 }, { 8, 0, 8, 6 }, { 8, 6, 0, 6 }, { 0, 6, 0, 0 },
    { 5, 0, 5, 1.9 }, { 5, 4.1, 5, 6 },                                   /* wide doorway */
    { 1.2, 0.6, 2.6, 0.6 }, { 2.6, 0.6, 2.6, 1.4 }, { 2.6, 1.4, 1.2, 1.4 }, { 1.2, 1.4, 1.2, 0.6 },
    { 6.8, 4.6, 7.6, 4.6 }, { 7.6, 4.6, 7.6, 5.4 }, { 7.6, 5.4, 6.8, 5.4 }, { 6.8, 5.4, 6.8, 4.6 },
};
const int SIM_ROOM_N = sizeof SIM_ROOM / sizeof SIM_ROOM[0];

void sim_init(Sim *s) { *s = (Sim){ .x = 2, .y = 3.5, .walls = SIM_ROOM, .n_walls = SIM_ROOM_N }; }

static double approach(double now, double target, double step) {
    return now < target ? fmin(target, now + step) : fmax(target, now - step);
}

/* Distance from the origin to the segment a + t(b-a), t in [t0, t1]. */
static double nearest(double ax, double ay, double bx, double by, double t0, double t1) {
    double dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    double t = len2 > 0 ? -(ax * dx + ay * dy) / len2 : t0;
    t = fmax(t0, fmin(t1, t));
    return hypot(ax + t * dx, ay + t * dy);
}

static double body_distance(const Sim *s, double x, double y) {
    double best = INFINITY;
    for (int i = 0; i < s->n_walls; i++) {
        const Wall *k = &s->walls[i];
        best = fmin(best, nearest(k->x1 - x, k->y1 - y, k->x2 - x, k->y2 - y, 0, 1));
    }
    return best - CHAIR_RADIUS;
}

void sim_step(Sim *s, double v_cmd, double w_cmd, double dt) {
    s->v = approach(s->v, v_cmd, SIM_ACCEL * dt);
    s->w = approach(s->w, w_cmd, SIM_TURN_ACCEL * dt);
    s->heading = remainder(s->heading + s->w * dt, 2 * M_PI);
    double x = s->x + s->v * cos(s->heading) * dt, y = s->y + s->v * sin(s->heading) * dt;
    if (body_distance(s, x, y) < 0) { s->collided = true; s->v = 0; return; }
    s->x = x;
    s->y = y;
}

/* Keep the part of t in [t0,t1] where p + t*q >= 0. */
static void clip(double p, double q, double *t0, double *t1) {
    if (q > 0) *t0 = fmax(*t0, -p / q);
    else if (q < 0) *t1 = fmin(*t1, -p / q);
    else if (p < 0) *t1 = -1;
}

void sim_ranges(const Sim *s, double out[RANGE_SECTORS]) {
    for (int k = 0; k < RANGE_SECTORS; k++) {
        double best = SIM_RANGE_MAX + CHAIR_RADIUS, mid = s->heading + k * M_PI / 4;
        double lx = cos(mid - M_PI / 8), ly = sin(mid - M_PI / 8);
        double rx = cos(mid + M_PI / 8), ry = sin(mid + M_PI / 8);
        for (int i = 0; i < s->n_walls; i++) {
            const Wall *q = &s->walls[i];
            double ax = q->x1 - s->x, ay = q->y1 - s->y, bx = q->x2 - s->x, by = q->y2 - s->y;
            double t0 = 0, t1 = 1;
            clip(lx * ay - ly * ax, lx * (by - ay) - ly * (bx - ax), &t0, &t1);
            clip(ax * ry - ay * rx, (bx - ax) * ry - (by - ay) * rx, &t0, &t1);
            if (t0 <= t1) best = fmin(best, nearest(ax, ay, bx, by, t0, t1));
        }
        out[k] = fmax(0, best - CHAIR_RADIUS);
    }
}
