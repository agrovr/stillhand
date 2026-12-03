#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <time.h>

static int speed;                       /* 0 to 100. This stands in for real motor hardware. */

#define PERMIT_MS 100                   /* how long one command lasts */

static uint64_t expires_ms;             /* when the permission runs out */
static timer_t expiry_timer;

static uint64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static bool locked;                     /* stopped by surprise: needs a 0 first */

static void stop_motor(void) {
    if (speed != 0) locked = true;
    speed = 0;
}

static void check_expiry(void) {
    if (speed == 0 || now_ms() < expires_ms) return;
    stop_motor();
    printf("motor: permission ran out, stopping\n");
    fflush(stdout);
}

static int set_speed(int wanted) {
    check_expiry();
    if (wanted == 0) locked = false;
    if (locked) return EPERM;
    uint64_t until = now_ms() + PERMIT_MS;      /* read the clock before starting the timer */
    struct itimerspec in = { .it_value.tv_nsec = PERMIT_MS * 1000000L };
    if (timer_settime(expiry_timer, 0, &in, NULL) == -1) {
        stop_motor();
        return errno;
    }
    expires_ms = until;
    speed = wanted;
    return EOK;
}

/* Runs when the timer fires. */
static int motor_expired(message_context_t *ctp, int code, unsigned flags, void *handle) {
    (void)ctp; (void)code; (void)flags; (void)handle;
    check_expiry();
    return 0;
}

/* Runs when a program writes to /dev/motor. */
static int motor_write(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb) {
    int err = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (err != EOK) return err;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    char text[16] = "";
    size_t n = _IO_WRITE_GET_NBYTES(msg);
    if (n == 0 || n >= sizeof text) return EINVAL;
    if (resmgr_msgget(ctp, text, n, sizeof msg->i) != (ssize_t)n) return EBADMSG;

    char *end;
    long wanted = strtol(text, &end, 10);
    if (end == text || (*end != '\0' && *end != '\n')) return EINVAL;
    if (wanted < 0 || wanted > 100) return EINVAL;

    err = set_speed((int)wanted);
    if (err != EOK) return err;
    _IO_SET_WRITE_NBYTES(ctp, n);
    return _RESMGR_NPARTS(0);
}

/* Runs when a program reads /dev/motor. */
static int motor_read(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb) {
    int err = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (err != EOK) return err;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    if (ocb->offset > 0) return _RESMGR_NPARTS(0);      /* already told you: end of file */

    check_expiry();
    char text[32];
    int len = speed ? snprintf(text, sizeof text, "running at %d\n", speed)
                    : snprintf(text, sizeof text, "stopped\n");
    size_t n = _IO_READ_GET_NBYTES(msg);
    if (n > (size_t)len) n = len;
    ocb->offset += n;
    MsgReply(ctp->rcvid, n, text, n);
    return _RESMGR_NOREPLY;
}

/* Runs when a program closes /dev/motor, or dies while it is open. */
static int motor_close(resmgr_context_t *ctp, void *reserved, iofunc_ocb_t *ocb) {
    if (ocb->ioflag & _IO_FLAG_WR) stop_motor();
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}

int main(void) {
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    static iofunc_attr_t attr;
    resmgr_attr_t resmgr_attr = { .nparts_max = 1, .msg_max_size = 2048 };

    dispatch_t *dpp = dispatch_create();
    if (!dpp) { perror("dispatch_create"); return 1; }

    int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, motor_expired, NULL);
    int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, coid, 40, code, 0);
    if (code == -1 || coid == -1 || timer_create(CLOCK_MONOTONIC, &event, &expiry_timer) == -1) {
        perror("timer");
        return 1;
    }

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.write = motor_write;
    io_funcs.read = motor_read;
    io_funcs.close_ocb = motor_close;
    iofunc_attr_init(&attr, S_IFCHR | 0600, NULL, NULL);

    if (resmgr_attach(dpp, &resmgr_attr, "/dev/motor", _FTYPE_ANY, 0,
                      &connect_funcs, &io_funcs, &attr) == -1) {
        perror("resmgr_attach");
        return 1;
    }

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        dispatch_context_t *next = dispatch_block(ctp);
        if (next) {
            ctp = next;
            dispatch_handler(ctp);
        }
    }
}
