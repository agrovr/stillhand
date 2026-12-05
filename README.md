<p align="center">
  <img src="panel/mark.svg" width="64" alt="">
</p>

<h1 align="center">Stillhand</h1>

<p align="center">
  Driving help for power wheelchairs, for people whose hands shake.<br>
  An AI steadies the joystick. A small, separate safety program on QNX 8.0 decides every move.
</p>

<p align="center">
  <a href="#run-it">Run it</a> &nbsp;&nbsp;
  <a href="#how-it-works">How it works</a> &nbsp;&nbsp;
  <a href="docs/evidence.md">The proof</a> &nbsp;&nbsp;
  <a href="codelab/motor-that-stops-itself/motor-that-stops-itself.md">Codelab</a>
</p>

<p align="center">
  <img src="docs/images/screen.jpg" width="900" alt="The Stillhand screen. The chair, seen from above, slows down because a table is 0.6 m ahead. Around it, a ring of ticks shows how long the motor may keep moving. On the left, a chart shows the shaky hand and the smoother AI steering.">
</p>

> [!IMPORTANT]
> The chair and the room are simulated. Stillhand has not been tried on a real chair or by real people, and it must not be used with one.

## Why

A shaking hand makes a joystick hard to use. AI can smooth out the shake, but AI is sometimes wrong, and software that moves a person should not be trusted just because it is usually right.

So Stillhand is built on one question: **what happens when any part of the chair crashes, freezes, or goes wrong?** The answer should always be one of two things: the chair stops, or the driver keeps control at a lower speed.

## Permission that runs out

The motor never gets a lasting "go". It gets permission for 100 milliseconds at a time.

The safety program renews that permission 50 times a second. If renewal stops for any reason, the permission runs out and the motor stops by itself. Nothing has to notice the failure first.

The ring on screen is that permission. Each tick is one millisecond, read from the motor program itself, so what you see is what the motor has left.

This means the AI, and even the safety program, are allowed to fail badly. They can crash or freeze, and the chair still ends up safe.

## What happens when something breaks

Most of these have a button on the screen, so you can try them yourself.

| What breaks | What the chair does |
|---|---|
| The AI crashes or freezes | The driver keeps control, at a lower speed |
| The AI sends wild commands | Each command is held between the lowest and highest thing the hand did in the last quarter second. Driving and turning are checked separately |
| The safety program crashes or freezes | Motor permission runs out, and the chair stops |
| The sensors go quiet | The chair stops |
| The joystick goes quiet, or the browser tab closes | The chair stops |
| The motor program crashes or freezes | The simulated wheels get no power, and the guardian restarts it. A real chair would also need a separate hardware cutoff for this |
| Another program tries to command the motor | QNX refuses |
| A program fails more than five times in ten seconds | It stays off. Without the AI, the chair can still be driven slowly. Without the motor, safety, or sensors, it stays stopped |

After most stops, the driver has to let go of the joystick before the chair will move again. A hand that was still pushing when things came back cannot make the chair jump.

## Run it

You need Ubuntu 22.04 (WSL is fine) and the free [QNX SDP 8.0](https://www.qnx.com/getqnx), installed in `~/qnx800`.

```bash
sudo apt install make gcc qemu-system-x86 python3 curl
source ~/qnx800/qnxsdp-env.sh
scripts/boot.sh
```

When you see `CHAIR_READY`, open <http://localhost:8080>. Drive with the arrow keys or drag the joystick. Turn on **Shaky hand**, then use the buttons to break things.

To run every test, use `scripts/test.sh`. It takes about 30 minutes, because it tries each fault 20 times.

## How it works

Stillhand is six programs. Each runs as its own user, with its own QNX security type, so a failure in one stays in that one.

```mermaid
flowchart LR
    panel["Screen and joystick<br><code>panel</code>"]
    intent["AI<br><code>intent</code>"]
    world["Simulated room<br><code>world</code>"]
    safety["Safety<br><code>safety</code>"]
    motor["Motor<br><code>motor</code>"]
    guardian["Guardian<br><code>guardian</code>"]

    panel -- joystick --> safety
    safety -- what the hand did --> intent
    intent -- suggestion --> safety
    world -- sensors --> safety
    safety -- "100 ms of permission, 50 times a second" --> motor
    motor -- wheel speed --> world
    guardian -. restarts .-> safety
    guardian -. restarts .-> motor
```

| Program | What it does | Trusted? |
|---|---|---|
| `motor` | Moves only while its permission lasts | Yes |
| `safety` | Checks every command. The only program allowed to command the motor | Yes |
| `guardian` | Starts the others, restarts what fails, and gives up when that is safer | Yes |
| `world` | The simulated room, chair, and sensors | Stand-in for real hardware |
| `intent` | The AI that guesses what a shaky hand means | No |
| `panel` | The screen and joystick | No |

The AI only ever makes a suggestion. The safety program ignores it if it is old, broken, or against the driver's direction, and keeps it inside what the driver's hand did in the last quarter second. The guardian watches all five other programs, not only the two drawn above.

### QNX features, and where to find them

| Feature | How Stillhand uses it | File |
|---|---|---|
| Resource managers | The motor and the safety program are paths that check every message | [src/motor.c](src/motor.c), [src/safety.c](src/safety.c) |
| Security policy | Only the safety program may command the motor. Even a program running as root is refused | [image/chair.secpol](image/chair.secpol) |
| Separate channels | Reading the motor's status never gives a way to command it | [src/motor.c](src/motor.c) |
| Pulses and timers | The fixed check every 20 ms, and the moment permission runs out | [src/common.c](src/common.c) |
| Fixed priorities | Motor first, then safety, then everyone else | [include/chair_ipc.h](include/chair_ipc.h) |
| Message timeouts | The safety program never waits on a program it does not trust | [src/common.c](src/common.c) |
| Process death events | Restarting what fails | [src/guardian.c](src/guardian.c) |
| Limited abilities | The guardian runs as root, but may only do what its type allows | [image/chair.secpol](image/chair.secpol) |

## The AI

A small neural network that runs on the QNX system itself, with no internet. [train/train.py](train/train.py) trains it on made-up shaky joystick signals.

On that test data, lower error is better:

| Method | Error (root mean square) |
|---|---|
| Raw joystick | 0.1751 |
| Best simple filter we tried | 0.0658 |
| Stillhand's AI | **0.0615** |

So it is a little better than a filter, on **synthetic data only**. No people took part. The next step would be recorded joystick data from people who have tremor, gathered with clinicians.

## What it does not do

- It has not been tested on a real chair or by real people, and it is not certified.
- A frozen screen program is not detected. The joystick goes quiet, so the chair stops, but someone has to restart it.
- The sensors are simulated. They are never wrong, only missing.
- The security rules cover commands between our programs. They do not stop a program from using up the processor or memory.
- The screen program holds one wider network permission, `network/jailroot`, because our network setup would not open a socket without it. It does not hold the permissions for network admin, raw sockets, or low ports.
- Whoever opens the screen first drives. There is no login, and the boot script only offers the screen to your own computer.

## For judges

| Criterion | Where to look |
|---|---|
| Technological Implementation | [QNX features and the files that use them](#qnx-features-and-where-to-find-them), and [every claim with its test](docs/evidence.md) |
| Design | [Run it](#run-it) and press the fault buttons. [How it looks, and why](docs/identity.md) |
| Potential Impact | [The research behind it](docs/research.md) |
| Innovation & AI Creativity | [The AI](#the-ai), and how it is kept in check in [lib/rules.c](lib/rules.c) |
| Codelab | [Make a Motor That Stops Itself](codelab/motor-that-stops-itself/motor-that-stops-itself.md) |

---

<sub>Made for the QNX Global Hackathon 2026. Built with AI coding help. Released under the [MIT license](LICENSE). The [Barlow](https://github.com/jpt/barlow) typeface uses the [SIL Open Font License](panel/barlow-license.txt).</sub>
