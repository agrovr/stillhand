/* Simulated chair and room. Stands in for real wheels and sensors. */
#include "common.h"
#include "chair_ipc.h"
#include "sim.h"
#include <string.h>

static Sim sim;
static double tilt_deg;
static int motor_fd = -1, safety_fd = -1;

static int on_period(message_context_t *ctp, int code, unsigned flags, void *handle) {
    (void)ctp; (void)code; (void)flags; (void)handle;
    MotorStatus m;
    if (fetch_from(&motor_fd, MOTOR_STATUS_PATH, &m, sizeof m, 10)) m.v = m.w = 0;   /* no motor gate, no power */
    sim_step(&sim, m.v, m.w, CONTROL_PERIOD_MS / 1000.0);
    SensorMsg s = { .tilt_deg = tilt_deg };
    sim_ranges(&sim, s.range_m);
    send_to(&safety_fd, SENSORS_PATH, &s, sizeof s, 10);
    return 0;
}

static int on_read(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb) {
    int e = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (e != EOK) return e;
    WorldStatus w = { sim.x, sim.y, sim.heading, sim.v, sim.w, tilt_deg, sim.collided };
    return give_read(ctp, msg, &w, sizeof w);
}

static int on_write(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb) {
    char c;
    int e = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (e == EOK) e = take_write(ctp, msg, &c, 1);
    if (e != EOK) return e;
    if (c == 't') tilt_deg = tilt_deg == 0 ? 14 : 0;
    else if (c == 'r') { sim_init(&sim); tilt_deg = 0; }
    else return EINVAL;
    _IO_SET_WRITE_NBYTES(ctp, 1);
    return _RESMGR_NPARTS(0);
}

int main(void) {
    static iofunc_attr_t attr;
    sim_init(&sim);
    dispatch_t *d = dispatch_create();
    if (!d) die("dispatch");
    attach_path(d, WORLD_PATH, &attr, 0644, UID_PANEL, on_write, on_read);
    int code = pulse_attach(d, MSG_FLAG_ALLOC_PULSE, 0, on_period, NULL);
    int coid = message_connect(d, MSG_FLAG_SIDE_CHANNEL);
    if (code < 0 || coid < 0) die("pulse");
    start_timer_pulse(coid, code, PRIO_WORLD, CONTROL_PERIOD_MS);
    serve(d);
}
