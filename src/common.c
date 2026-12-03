#include "common.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/netmgr.h>
#include <time.h>
#include <unistd.h>

#define SERVER_MSG_MAX 2048

uint64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void die(const char *what) { perror(what); exit(1); }

/* A server that has stopped answering must not be able to stop its client. */
static void limit_next_call(int timeout_ms) {
    uint64_t ns = (uint64_t)timeout_ms * 1000000;
    struct sigevent ev;
    SIGEV_UNBLOCK_INIT(&ev);
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &ev, &ns, NULL);
}

static int reach(int *fd, const char *path, int flags, int timeout_ms) {
    if (*fd >= 0) return 0;
    limit_next_call(timeout_ms);
    *fd = open(path, flags | O_CLOEXEC);
    return *fd < 0 ? -1 : 0;
}

/* After a timeout the server may be frozen, and close() would wait for it. Keep the connection.
   After any other error drop it without a message, so a frozen server cannot hold us here either. */
static int finish(int *fd, int got, int n) {
    if (got == n) return 0;
    int e = got < 0 ? errno : EIO;
    if (e != ETIMEDOUT) {
        ConnectDetach(*fd);
        *fd = -1;
    }
    errno = e;
    return -1;
}

int send_to(int *fd, const char *path, const void *msg, int n, int timeout_ms) {
    if (reach(fd, path, O_WRONLY, timeout_ms)) return -1;
    limit_next_call(timeout_ms);
    return finish(fd, write(*fd, msg, n), n);
}

int fetch_from(int *fd, const char *path, void *msg, int n, int timeout_ms) {
    if (reach(fd, path, O_RDONLY, timeout_ms)) return -1;
    limit_next_call(timeout_ms);
    return finish(fd, read(*fd, msg, n), n);
}

int take_write(resmgr_context_t *ctp, io_write_t *msg, void *buf, int n) {
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    if (_IO_WRITE_GET_NBYTES(msg) != (size_t)n) return EBADMSG;
    /* The header claims n bytes; check that the client really sent them. */
    if (resmgr_msgget(ctp, buf, n, sizeof msg->i) != n) return EBADMSG;
    return EOK;
}

int give_read(resmgr_context_t *ctp, io_read_t *msg, const void *buf, int n) {
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    if (_IO_READ_GET_NBYTES(msg) < (size_t)n) return EMSGSIZE;
    _IO_SET_READ_NBYTES(ctp, n);
    MsgReply(ctp->rcvid, n, buf, n);
    return _RESMGR_NOREPLY;
}

static int no_write(resmgr_context_t *ctp, io_write_t *msg, iofunc_ocb_t *ocb) {
    (void)ctp; (void)msg; (void)ocb;
    return EPERM;
}

static int no_read(resmgr_context_t *ctp, io_read_t *msg, iofunc_ocb_t *ocb) {
    (void)ctp; (void)msg; (void)ocb;
    return EPERM;
}

void attach_path(dispatch_t *dpp, const char *path, iofunc_attr_t *attr, int mode, int uid,
                 int (*on_write)(resmgr_context_t *, io_write_t *, iofunc_ocb_t *),
                 int (*on_read)(resmgr_context_t *, io_read_t *, iofunc_ocb_t *)) {
    static resmgr_attr_t rattr = { .nparts_max = 1, .msg_max_size = SERVER_MSG_MAX };
    resmgr_connect_funcs_t *c = calloc(1, sizeof *c);
    resmgr_io_funcs_t *io = calloc(1, sizeof *io);
    if (!c || !io) die("memory");
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, c, _RESMGR_IO_NFUNCS, io);
    io->write = on_write ? on_write : no_write;
    io->read = on_read ? on_read : no_read;
    iofunc_attr_init(attr, S_IFNAM | mode, NULL, NULL);
    attr->uid = uid;
    attr->gid = uid;
    if (resmgr_attach(dpp, &rattr, path, _FTYPE_ANY, 0, c, io, attr) < 0) die(path);
}

int start_timer_pulse(int coid, int code, int prio, int period_ms) {
    struct sigevent ev;
    timer_t id;
    SIGEV_PULSE_INIT(&ev, coid, prio, code, 0);
    if (timer_create(CLOCK_MONOTONIC, &ev, &id) < 0) die("timer");
    struct itimerspec t = { 0 };
    t.it_value.tv_nsec = t.it_interval.tv_nsec = period_ms * 1000000L;
    if (period_ms && timer_settime(id, 0, &t, NULL) < 0) die("timer");
    return id;
}

void serve(dispatch_t *dpp) {
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) die("dispatch");
    for (;;) {
        dispatch_context_t *got = dispatch_block(ctp);
        if (got) { ctp = got; dispatch_handler(ctp); }
        else if (errno != EINTR && errno != EFAULT && errno != ESRCH) die("dispatch");
    }
}
