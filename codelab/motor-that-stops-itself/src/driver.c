/* Asks for the same speed 50 times a second, like a control loop would. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    const char *speed = argc > 1 ? argv[1] : "50";
    int fd = open("/dev/motor", O_WRONLY);
    if (fd == -1) { perror("driver: open"); return 1; }
    for (;;) {
        if (write(fd, speed, strlen(speed)) == -1) {
            perror("driver: motor refused");
            return 1;
        }
        usleep(20000);
    }
}
