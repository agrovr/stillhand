/* Motor gate on its own. Runs as root with no policy, so it may command the motor. */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>
#include <unistd.h>
#include "chair_ipc.h"
static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("  FAIL %s:%d %s (errno %d)\n", __func__, __LINE__, #c, errno); } } while (0)
static int ctl, st;
static MotorStatus status(void) { MotorStatus m; memset(&m, 0xff, sizeof m); CHECK(read(st, &m, sizeof m) == (int)sizeof m); return m; }
static int command(double v, double w) { MotorCommand c = { v, w }; return write(ctl, &c, sizeof c); }
static void starts_stopped(void) { MotorStatus m = status(); CHECK(m.v == 0 && m.w == 0 && m.left_ms == 0 && m.since_ms == -1); }
static void runs_while_permitted(void) {
    for (int i = 0; i < 20; i++) { CHECK(command(1, 0.5) == sizeof(MotorCommand)); delay(20); MotorStatus m = status(); CHECK(m.v == 1 && m.w == 0.5 && m.left_ms > 0 && m.left_ms <= PERMIT_MS); }
}
static void stops_when_permission_expires(void) {
    command(1, 0); CHECK(status().v == 1); uint32_t e = status().expired; delay(PERMIT_MS + 30);
    MotorStatus m = status(); CHECK(m.v == 0 && m.w == 0 && m.left_ms == 0); CHECK(m.expired == e + 1);
}
static void zero_command_is_not_an_expiry(void) {
    command(0, 0); uint32_t e = status().expired; delay(PERMIT_MS + 30); CHECK(status().expired == e);
}
static void bad_command_rejected_and_stops(void) {
    double bad[] = { NAN, INFINITY, -INFINITY, SPEED_MAX + 0.01, -SPEED_MAX - 0.01 };
    for (int i = 0; i < 5; i++) {
        command(1, 0); errno = 0; CHECK(command(bad[i], 0) == -1 && errno == EINVAL); CHECK(status().v == 0);
        command(1, 0); errno = 0; CHECK(command(0, bad[i] * 1.2) == -1 && errno == EINVAL); CHECK(status().v == 0);
    }
}
static void wrong_size_rejected(void) {
    char b[64] = { 0 };
    for (int n = 1; n < 64; n++) if (n != sizeof(MotorCommand)) { errno = 0; CHECK(write(ctl, b, n) == -1 && errno == EBADMSG); }
    CHECK(command(0.5, 0) == sizeof(MotorCommand)); CHECK(status().v == 0.5);
}
static void message_that_lies_about_its_size_rejected(void) {
    io_write_t m; memset(&m, 0, sizeof m); m.i.type = _IO_WRITE; m.i.combine_len = sizeof m.i; m.i.nbytes = sizeof(MotorCommand); m.i.xtype = _IO_XTYPE_NONE;
    errno = 0; CHECK(MsgSend(ctl, &m, sizeof m.i, NULL, 0) == -1 && errno == EBADMSG);
    char junk[3] = { 1, 1, 0 }; CHECK(MsgSend(ctl, junk, sizeof junk, NULL, 0) == -1);
    CHECK(command(0.5, 0) == sizeof(MotorCommand));
}
static void status_path_cannot_command(void) { MotorCommand c = { 1, 0 }; int f = open(MOTOR_STATUS_PATH, O_WRONLY); if (f >= 0) { CHECK(write(f, &c, sizeof c) == -1); close(f); } CHECK(status().v != 1); }
int main(void) {
    ctl = open(MOTOR_PATH, O_WRONLY); st = open(MOTOR_STATUS_PATH, O_RDONLY); CHECK(ctl >= 0); CHECK(st >= 0);
    if (ctl >= 0 && st >= 0) { starts_stopped(); runs_while_permitted(); stops_when_permission_expires(); zero_command_is_not_an_expiry();
        bad_command_rejected_and_stops(); wrong_size_rejected(); message_that_lies_about_its_size_rejected(); status_path_cannot_command(); }
    printf("motor: %d checks, %d failed\n", checks, failed); return failed != 0;
}
