#ifndef COMMON_H
#define COMMON_H
#include <stdint.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
uint64_t now_ms(void);
/* Writes exactly n bytes, waiting at most timeout_ms once connected. Opens *fd when needed.
   The first open can wait on a frozen server: only call from a thread that may be held up. */
int send_to(int *fd, const char *path, const void *msg, int n, int timeout_ms);
/* Same rules, for reading exactly n bytes. */
int fetch_from(int *fd, const char *path, void *msg, int n, int timeout_ms);
/* Copies a write of exactly n bytes into buf. Returns EOK, or an errno if the message is the wrong size. */
int take_write(resmgr_context_t *ctp, io_write_t *msg, void *buf, int n);
/* Replies to a read with the whole struct every time. */
int give_read(resmgr_context_t *ctp, io_read_t *msg, const void *buf, int n);
void attach_path(dispatch_t *dpp, const char *path, iofunc_attr_t *attr, int mode, int uid,
                 int (*on_write)(resmgr_context_t *, io_write_t *, iofunc_ocb_t *),
                 int (*on_read)(resmgr_context_t *, io_read_t *, iofunc_ocb_t *));
int start_timer_pulse(int coid, int code, int prio, int period_ms);
void serve(dispatch_t *dpp);          /* never returns */
void die(const char *what);
#endif
