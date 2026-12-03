#include "chair.h"
#include <math.h>

static bool command_ok(const Command *c) {
    return isfinite(c->v) && isfinite(c->w) && fabs(c->v) <= 1 && fabs(c->w) <= 1;
}

/* A timestamp from the future is as untrustworthy as an old one. */
static bool is_fresh(uint64_t t_ms, uint64_t now_ms, uint64_t max_age_ms) {
    return t_ms <= now_ms && now_ms - t_ms <= max_age_ms;
}

static bool sensors_ok(const SafetyIn *in) {
    if (!is_fresh(in->sensor_t_ms, in->now_ms, SENSOR_STALE_MS) || !isfinite(in->tilt_deg)) return false;
    for (int i = 0; i < RANGE_SECTORS; i++)
        if (!isfinite(in->range_m[i]) || in->range_m[i] < 0) return false;
    return true;
}

double safety_speed_limit(double clearance_m) {
    double room = clearance_m - OBSTACLE_MARGIN;
    if (!(room > 0)) return 0;
    /* solve v*REACTION_S + v^2/(2*BRAKE_PLANNED) = room */
    double lag = BRAKE_PLANNED * REACTION_S;
    double v = sqrt(lag * lag + 2 * BRAKE_PLANNED * room) - lag;
    return v < SPEED_MIN ? 0 : v;
}

static double clearance(const SafetyIn *in, double v) {
    const double *r = in->range_m;
    return v > 0 ? fmin(r[0], fmin(r[1], r[7])) : fmin(r[4], fmin(r[3], r[5]));
}

static SafetyOut stop(SafetyState *s, StopReason why) {
    s->armed = false;
    s->hist_n = s->hist_i = 0;
    return (SafetyOut){ 0, 0, why, 0 };
}

static void remember(SafetyState *s, const Command *raw) {
    s->hist[s->hist_i] = *raw;
    s->hist_i = (s->hist_i + 1) % RAW_HISTORY;
    if (s->hist_n < RAW_HISTORY) s->hist_n++;
}

/* The AI may smooth the driver's command, never invent or reverse one: each axis stays
   between the lowest and highest value the hand gave in the last quarter second. */
static bool ai_usable(const SafetyState *s, const SafetyIn *in, Command *out) {
    if (!command_ok(&in->ai) || !is_fresh(in->ai.t_ms, in->now_ms, AI_STALE_MS)) return false;
    double lo_v = 1, hi_v = -1, lo_w = 1, hi_w = -1, mean_v = 0, mean_w = 0;
    for (int i = 0; i < s->hist_n; i++) {
        lo_v = fmin(lo_v, s->hist[i].v); hi_v = fmax(hi_v, s->hist[i].v);
        lo_w = fmin(lo_w, s->hist[i].w); hi_w = fmax(hi_w, s->hist[i].w);
        mean_v += s->hist[i].v;
        mean_w += s->hist[i].w;
    }
    if (mean_v * in->ai.v + mean_w * in->ai.w < 0) return false;
    *out = in->ai;
    out->v = fmax(lo_v, fmin(hi_v, out->v));
    out->w = fmax(lo_w, fmin(hi_w, out->w));
    return true;
}

SafetyOut safety_step(SafetyState *s, const SafetyIn *in) {
    if (in->now_ms < s->last_ms) { s->centred = false; return stop(s, STOP_INPUT); }
    s->last_ms = in->now_ms;

    if (!command_ok(&in->raw) || !is_fresh(in->raw.t_ms, in->now_ms, INPUT_STALE_MS)) {
        s->centred = false;
        return stop(s, STOP_INPUT);
    }
    bool centred = fabs(in->raw.v) <= CENTRE_BAND && fabs(in->raw.w) <= CENTRE_BAND;
    if (centred && !s->centred) s->centred_since_ms = in->now_ms;
    s->centred = centred;
    uint64_t released_ms = centred ? in->now_ms - s->centred_since_ms : 0;

    if (!sensors_ok(in)) return stop(s, STOP_SENSOR);
    if (fabs(in->tilt_deg) >= TILT_STOP_DEG) return stop(s, STOP_TILT);

    if (!s->armed) {
        if (released_ms < CENTRE_REARM_MS) return (SafetyOut){ 0, 0, STOP_NEED_CENTRE, 0 };
        s->armed = true;
    }
    remember(s, &in->raw);
    if (released_ms >= CENTRE_STOP_MS) return (SafetyOut){ 0, 0, OK, 0 };

    SafetyOut out = { 0, 0, OK, 0 };
    Command want;
    double cap = SPEED_MAX;
    if (!ai_usable(s, in, &want)) {
        want = in->raw;
        cap = SPEED_REDUCED;
        out.reason = LIMITED_NO_AI;
    }
    out.v = fmax(-cap, fmin(cap, want.v * SPEED_MAX));
    out.w = want.w * TURN_MAX;

    if (fabs(out.v) > 0) {
        double limit = safety_speed_limit(clearance(in, out.v));
        int side = out.v > 0 ? 1 : -1;
        if (limit == 0 && fabs(out.v) >= SPEED_MIN) { out = stop(s, STOP_OBSTACLE); out.side = side; return out; }
        if (fabs(out.v) > limit) {
            out.v = copysign(limit, out.v);
            out.reason = LIMITED_OBSTACLE;
            out.side = side;
        }
    }
    return out;
}
