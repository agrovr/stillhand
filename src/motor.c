/* Motor gate. Every command is a permission to move that lasts PERMIT_MS.
   If nobody renews it, the motors stop, whatever happened to everyone else. */
#include "common.h"
#include "chair_ipc.h"
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <string.h>
#include <sys/neutrino.h>
#include <time.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static MotorCommand moving;
static uint64_t granted_ms;
static bool permitted, ever;
static uint32_t granted, expired, rejected;
static timer_t expiry;

static void stop_motors(void) { moving = (MotorCommand){ 0, 0 }; permitted = false; }

static void check_expiry(void) {            /* lock held */
    if (!permitted || now_ms() - granted_ms < PERMIT_MS) return;
    if (moving.v != 0 || moving.w != 0) expired++;
    stop_motors();
}

static int on_command(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb) {
    MotorCommand c;
    int e = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (e == EOK) e = take_write(ctp, msg, &c, sizeof c);
    if (e == EOK && !(isfinite(c.v) && isfinite(c.w) && fabs(c.v) <= SPEED_MAX && fabs(c.w) <= TURN_MAX)) e = EINVAL;
    pthread_mutex_lock(&lock);
    check_expiry();
    if (e != EOK) {
        rejected++;
        stop_motors();
    } else {
        moving = c;
        granted_ms = now_ms();
        permitted = ever = true;
        granted++;
        struct itimerspec t = { .it_value.tv_nsec = PERMIT_MS * 1000000L };
        timer_settime(expiry, 0, &t, NULL);
    }
    pthread_mutex_unlock(&lock);
    if (e != EOK) return e;
    _IO_SET_WRITE_NBYTES(ctp, sizeof c);
    return _RESMGR_NPARTS(0);
}

static int on_expiry(message_context_t *ctp, int code, unsigned flags, void *handle) {
    (void)ctp; (void)code; (void)flags; (void)handle;
    pthread_mutex_lock(&lock);
    check_expiry();
    pthread_mutex_unlock(&lock);
    return 0;
}

static int on_status(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb) {
    int e = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (e != EOK) return e;
    pthread_mutex_lock(&lock);
    check_expiry();
    uint64_t age = now_ms() - granted_ms;
    MotorStatus s = {
        .v = moving.v, .w = moving.w,
        .left_ms = permitted ? (int32_t)(PERMIT_MS - age) : 0,
        .since_ms = ever ? (int32_t)(age > INT32_MAX ? INT32_MAX : age) : -1,
        .granted = granted, .expired = expired, .rejected = rejected,
    };
    pthread_mutex_unlock(&lock);
    return give_read(ctp, msg, &s, sizeof s);
}

/* Status has its own channel, so reading it never implies permission to command. */
static void *status_thread(void *arg) { serve(arg); return NULL; }

int main(void) {
    static iofunc_attr_t command_attr, status_attr;
    dispatch_t *command = dispatch_create(), *status = dispatch_create();
    if (!command || !status) die("dispatch");

    pthread_mutexattr_t ma;
    pthread_mutexattr_init(&ma);
    pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);
    pthread_mutex_init(&lock, &ma);

    attach_path(command, MOTOR_PATH, &command_attr, 0200, UID_SAFETY, on_command, NULL);
    int code = pulse_attach(command, MSG_FLAG_ALLOC_PULSE, 0, on_expiry, NULL);
    int coid = message_connect(command, MSG_FLAG_SIDE_CHANNEL);
    if (code < 0 || coid < 0) die("pulse");
    expiry = start_timer_pulse(coid, code, PRIO_MOTOR, 0);
    attach_path(status, MOTOR_STATUS_PATH, &status_attr, 0444, UID_MOTOR, NULL, on_status);

    pthread_t t;
    if (pthread_create(&t, NULL, status_thread, status) != 0) die("thread");
    serve(command);
}
