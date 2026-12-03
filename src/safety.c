/* The only program allowed to command the motors. It never waits for anyone it does not trust:
   the others send to it, and it uses the newest value it has. */
#include "common.h"
#include "chair_ipc.h"
#include <string.h>

static SafetyState state;
static SafetyStatus now;
static uint64_t sensor_t;
static bool heard_raw, heard_ai, heard_sensor;
static int motor_fd = -1;

/* Times are stamped here, on arrival, so a sender cannot claim to be fresh. */
static int on_stick(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb, Command *into, bool *heard) {
    StickMsg m;
    int e = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (e == EOK) e = take_write(ctp, msg, &m, sizeof m);
    if (e != EOK) return e;
    *into = (Command){ m.v, m.w, now_ms() };
    *heard = true;
    _IO_SET_WRITE_NBYTES(ctp, sizeof m);
    return _RESMGR_NPARTS(0);
}
static int on_joystick(resmgr_context_t *c, io_write_t *m, iofunc_ocb_t *o) { return on_stick(c, m, o, &now.raw, &heard_raw); }
static int on_suggest(resmgr_context_t *c, io_write_t *m, iofunc_ocb_t *o) { return on_stick(c, m, o, &now.ai, &heard_ai); }

static int on_sensors(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb) {
    SensorMsg m;
    int e = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (e == EOK) e = take_write(ctp, msg, &m, sizeof m);
    if (e != EOK) return e;
    memcpy(now.range_m, m.range_m, sizeof now.range_m);
    now.tilt_deg = m.tilt_deg;
    sensor_t = now_ms();
    heard_sensor = true;
    _IO_SET_WRITE_NBYTES(ctp, sizeof m);
    return _RESMGR_NPARTS(0);
}

static int32_t age(bool heard, uint64_t t) { return heard ? (int32_t)(now_ms() - t) : -1; }

static int on_status(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb) {
    int e = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (e != EOK) return e;
    SafetyStatus s = now;
    s.raw_age_ms = age(heard_raw, now.raw.t_ms);
    s.ai_age_ms = age(heard_ai, now.ai.t_ms);
    s.sensor_age_ms = age(heard_sensor, sensor_t);
    return give_read(ctp, msg, &s, sizeof s);
}

static int on_period(message_context_t *ctp, int code, unsigned flags, void *handle) {
    (void)ctp; (void)code; (void)flags; (void)handle;
    SafetyIn in = { .now_ms = now_ms(), .raw = now.raw, .ai = now.ai, .sensor_t_ms = sensor_t, .tilt_deg = now.tilt_deg };
    memcpy(in.range_m, now.range_m, sizeof in.range_m);
    now.out = safety_step(&state, &in);
    if (now.out.reason < STOP_INPUT) now.cause = OK;
    else if (now.out.reason != STOP_NEED_CENTRE) now.cause = now.out.reason;
    if (now.out.reason != STOP_NEED_CENTRE) now.cause_side = now.out.side;
    now.cycles++;
    MotorCommand c = { now.out.v, now.out.w };
    send_to(&motor_fd, MOTOR_PATH, &c, sizeof c, 10);
    return 0;
}

int main(void) {
    static iofunc_attr_t a[4];
    now.out.reason = STOP_INPUT;
    dispatch_t *d = dispatch_create();
    if (!d) die("dispatch");
    attach_path(d, SENSORS_PATH, &a[0], 0200, UID_WORLD, on_sensors, NULL);
    attach_path(d, JOYSTICK_PATH, &a[1], 0200, UID_PANEL, on_joystick, NULL);
    attach_path(d, SUGGEST_PATH, &a[2], 0200, UID_INTENT, on_suggest, NULL);
    attach_path(d, SAFETY_STATUS_PATH, &a[3], 0444, UID_SAFETY, NULL, on_status);
    int code = pulse_attach(d, MSG_FLAG_ALLOC_PULSE, 0, on_period, NULL);
    int coid = message_connect(d, MSG_FLAG_SIDE_CHANNEL);
    if (code < 0 || coid < 0) die("pulse");
    start_timer_pulse(coid, code, PRIO_SAFETY, CONTROL_PERIOD_MS);
    serve(d);
}
