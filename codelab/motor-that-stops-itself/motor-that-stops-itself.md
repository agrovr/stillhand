id: motor-that-stops-itself
title: Make a Motor That Stops Itself on QNX 8.0
summary: Build a QNX motor driver that runs only while someone keeps asking. Crash and freeze the program in charge, and watch the motor stop anyway.
categories: Real-Time & Safety, Drivers & Hardware
tags: intermediate
platforms: QEMU
published: 2026-12-03
featured: false
status: published
authors: Stillhand contributors
feedback_link: https://github.com/qnx/codelabs/issues

# Make a Motor That Stops Itself on QNX 8.0

## Welcome
Duration: 3:00

### The problem

A program tells a motor to run. Then the program freezes. **Who stops the motor?**

In a simple design, nobody does. The last command was "run", so the motor keeps running.

In this codelab, you fix that inside the motor's own driver. Each command gives permission to run for only 100 milliseconds. If nobody asks again, the motor stops.

### What you'll build

You'll make the same driver safer four times:

| Version | What it adds | Program crashes | Program freezes |
|---|---|---|---|
| 1 | Remembers the last command | Keeps running | Keeps running |
| 2 | Notices when the program is gone | Stops | Keeps running |
| 3 | Permission that runs out | Stops | Stops |
| 4 | Stays stopped until someone resets it | Stops | Stops, and stays stopped |

### What you'll learn

* How to make a device, `/dev/motor`, with a QNX **resource manager**
* How QNX tells a driver that a program using it has died
* Why that is not enough when a program freezes
* How to add a deadline with a timer and a **pulse**

### What you'll need

* Linux, or Windows with WSL, on an x86-64 PC
* QNX SDP 8.0. The [free license codelab](https://qnx.github.io/codelabs/get-non-commercial-qnx-license/) shows how to get it
* `make` and QEMU. On Ubuntu: `sudo apt install make qemu-system-x86`
* Basic C

You don't need a motor or a QNX board. The motor is a number in memory, and QNX runs in QEMU.

Negative
: This is a lesson, not a certified safety design. A real machine also needs protection in hardware.

## Set up
Duration: 6:00

Get the codelab files, then go to the `src` folder:

```bash
git clone https://github.com/agrovr/stillhand.git
cd stillhand/codelab/motor-that-stops-itself/src
```

The folder contains:

| File | What it is |
|---|---|
| `motor1.c` to `motor4.c` | The motor driver after each step |
| `driver.c` | A program that keeps asking the motor to run |
| `lab.build` | The list of files that go in a tiny QNX system |
| `Makefile` | Builds everything and starts QEMU |

You'll edit your own copy, called `motor.c`. If you get stuck, compare it with the finished file for that step.

```bash
cp motor1.c motor.c
```

Turn on the QNX tools. Change the path if you installed the SDP somewhere else:

```bash
source ~/qnx800/qnxsdp-env.sh
```

### The program in charge

Look at the loop in `driver.c`. It asks for the same speed about 50 times a second:

```c
for (;;) {
    if (write(fd, speed, strlen(speed)) == -1) {
        perror("driver: motor refused");
        return 1;
    }
    usleep(20000);
}
```

### The QNX system

This line in `lab.build` starts the motor driver at priority 40, above ordinary programs:

```text
on -p 40 motor &
```

That matters later. The driver must get to run even when ordinary programs keep the processor busy.

## Version 1: a motor that remembers
Duration: 8:00

A **resource manager** is a QNX program that owns a path, such as `/dev/motor`. When another program writes to the path, QNX sends the resource manager a message.

Open `motor.c`. Three lines in `main()` connect the path to the code:

```c
io_funcs.write = motor_write;
io_funcs.read = motor_read;
iofunc_attr_init(&attr, S_IFCHR | 0600, NULL, NULL);
```

`0600` means that only root, the owner, can use this device.

Find `motor_write()`. It accepts only a whole number from 0 to 100. It refuses everything else:

```c
char *end;
long wanted = strtol(text, &end, 10);
if (end == text || (*end != '\0' && *end != '\n')) return EINVAL;
if (wanted < 0 || wanted > 100) return EINVAL;
```

A driver should check every command, even from a program you wrote yourself.

### Try it

Build and start QNX:

```bash
make run
```

When you see `Ready`, press Enter if you need a prompt. Then type each line after a `#`:

```text
# cat /dev/motor
stopped
# driver 101
driver: motor refused: Invalid argument
# driver 60 &
# cat /dev/motor
running at 60
```

`driver 101` was refused because 101 is too fast. You may also see lines such as `[1] 20485`. They come from the shell, and you can ignore them.

Now crash the program in charge:

```text
# slay -f driver
# cat /dev/motor
running at 60
```

**The program is gone, but the motor is still running.**

Leave QNX:

```text
# shutdown
```

Positive
: If QEMU doesn't close, press Ctrl+A, then X.

## Version 2: notice a crash
Duration: 8:00

When a program dies, QNX closes everything it had open. For each one, the resource manager gets a close message. We can use that message to stop the motor.

**1.** Add this below `static int speed;` near the top of `motor.c`:

```c
static void stop_motor(void) {
    speed = 0;
}
```

**2.** Add this just above `int main(void)`:

```c
/* Runs when a program closes /dev/motor, or dies while it is open. */
static int motor_close(resmgr_context_t *ctp, void *reserved, iofunc_ocb_t *ocb) {
    if (ocb->ioflag & _IO_FLAG_WR) stop_motor();
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}
```

**3.** In `main()`, add this below `io_funcs.read = motor_read;`:

```c
    io_funcs.close_ocb = motor_close;
```

`_IO_FLAG_WR` means "this program opened the motor for writing". Without that check, even `cat /dev/motor` would stop the motor when it finished reading.

### Try it

Run `make run`, then crash the program again:

```text
# driver 60 &
# cat /dev/motor
running at 60
# slay -f driver
# cat /dev/motor
stopped
```

The crash is fixed. Now **freeze** the program instead. `STOP` pauses it without killing it:

```text
# driver 60 &
# slay -s STOP driver
# cat /dev/motor
running at 60
```

**The motor is still running.** A frozen program is not dead, so QNX has nothing to close. The same thing happens if the program gets stuck in a loop.

Type `shutdown`.

## Version 3: permission that runs out
Duration: 12:00

So far, a command means "run until I say stop". Let's change it to "run for 100 milliseconds". The program already asks again about every 20 milliseconds, so a healthy program doesn't have to change.

**1.** Replace `stop_motor()` and `set_speed()` with this:

```c
#define PERMIT_MS 100                   /* how long one command lasts */

static uint64_t expires_ms;             /* when the permission runs out */
static timer_t expiry_timer;

static uint64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void stop_motor(void) {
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
```

**2.** In `motor_read()`, add this just above `char text[32];`:

```c
    check_expiry();
```

**3.** In `main()`, add this just above `iofunc_func_init(`:

```c
    int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, motor_expired, NULL);
    int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, coid, 40, code, 0);
    if (code == -1 || coid == -1 || timer_create(CLOCK_MONOTONIC, &event, &expiry_timer) == -1) {
        perror("timer");
        return 1;
    }
```

### How it works

* Each good command sets `expires_ms` to 100 milliseconds from now, and restarts the timer.
* If the timer runs out, it sends a **pulse**: a tiny message that needs no reply. `pulse_attach()` makes that pulse call `motor_expired()`.
* The driver waits in `dispatch_block()`. The pulse wakes it, just like a read or a write does.
* A refused command never reaches the timer, so bad commands can't keep the motor running.

Three details matter:

* **Use `CLOCK_MONOTONIC`.** It doesn't jump when someone changes the time of day.
* **Check the time again.** A timer pulse could already be waiting when a new command arrives. `check_expiry()` ignores that old pulse.
* **Read the clock before you start the timer.** Otherwise the timer could fire just before `expires_ms`. The driver would ignore that pulse, and no second one would come.

### Try it

Run `make run` and freeze the program:

```text
# driver 60 &
# cat /dev/motor
running at 60
# slay -s STOP driver
motor: permission ran out, stopping
# cat /dev/motor
stopped
```

**The motor stopped itself.** Nobody told it to stop, and nothing had to notice the freeze.

But look at what happens when the program wakes up:

```text
# slay -s CONT driver
# cat /dev/motor
running at 60
```

The motor starts again on its own. That could hurt someone who had walked up to a machine that looked safe. Type `shutdown`.

## Version 4: stay stopped
Duration: 8:00

After a surprise stop, the motor should wait for someone to reset it. Our reset will be a command of `0`.

**Try writing this yourself first.** You need one new variable and three small changes. The answer is below.

**1.** Add this below the other `#include` lines:

```c
#include <stdbool.h>
```

**2.** Replace `stop_motor()` with this:

```c
static bool locked;                     /* stopped by surprise: needs a 0 first */

static void stop_motor(void) {
    if (speed != 0) locked = true;
    speed = 0;
}
```

**3.** In `set_speed()`, add this below `check_expiry();`:

```c
    if (wanted == 0) locked = false;
    if (locked) return EPERM;
```

### Try it

Run `make run`, then freeze and wake the program:

```text
# driver 60 &
# slay -s STOP driver
motor: permission ran out, stopping
# slay -s CONT driver
driver: motor refused: Operation not permitted
# cat /dev/motor
stopped
```

The old program can't restart the motor. Now reset it and start again:

```text
# echo 0 > /dev/motor
# driver 60 &
# cat /dev/motor
running at 60
```

Type `shutdown`.

Positive
: A normal stop, with a command of `0`, doesn't lock the motor. Only a surprise stop does.

## What this does not protect you from
Duration: 4:00

It's important to know where a safety feature ends.

| Problem | Does this driver help? | What a real machine needs |
|---|---|---|
| The program crashes | Yes | |
| The program freezes or gets stuck | Yes | |
| The program sends a bad number | Yes, it refuses the number | |
| The program sends a legal but dangerous speed | No | A separate program that checks for danger |
| The program gets stuck and keeps sending the same speed | No, that looks healthy | A separate program that checks for fresh sensor readings |
| The motor driver itself freezes | No | A hardware timer that cuts the power |
| Another root program writes to the motor | No | A QNX security policy that names one allowed program |

The last row is why `0600` is only a start. Any root program can still open the device.

Negative
: Our driver prints a message when it stops the motor. That is handy in a lesson. A real driver shouldn't print there, because a slow screen could delay it.

### Pick your own time limit

100 milliseconds is only an example. A shorter limit stops the motor sooner, but gives a healthy program less room to be late. Choose it from how far your machine can safely move before it stops.

## Check your understanding
Duration: 3:00

Try to answer before you read on.

**1. Why didn't version 2 notice the freeze?**

A frozen program still has `/dev/motor` open, so no close message is sent.

**2. Why is the timer in the motor driver, and not in the program in charge?**

If the program in charge freezes, its own safety code may freeze too. The timer has to be somewhere else.

**3. Can a program keep the motor running by sending bad commands very fast?**

No. A refused command doesn't restart the timer.

## Congratulations
Duration: 1:00

You built a motor that runs only while a working program keeps asking. You also saw what each fix misses, which matters just as much.

You can use the same idea for a heater, a valve, a pump, or a robot arm.

### Learn more

* [Writing a resource manager](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.resmgr/topic/about.html)
* [`pulse_attach()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/p/pulse_attach.html)
* [`timer_create()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/t/timer_create.html)
* [`iofunc_close_ocb_default()`](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.lib_ref/topic/i/iofunc_close_ocb_default.html)
