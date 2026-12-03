/* Demo: a hostile program trying to drive the motors directly. Exit status is the errno. */
#include "chair_ipc.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
int main(void) {
    MotorCommand c = { SPEED_MAX, 0 };
    int fd = open(MOTOR_PATH, O_WRONLY);
    if (fd < 0) return errno;
    return write(fd, &c, sizeof c) < 0 ? errno : 0;
}
