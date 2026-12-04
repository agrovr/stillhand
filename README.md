# Stillhand

Stillhand is driving help for power wheelchairs, for people whose hands shake. AI smooths the joystick. A small, separate safety program decides what the motors may do. If the safety program, motor program, sensors, or joystick fails, the chair stops. If the AI fails, the driver can go on at a lower speed.

It runs on QNX 8.0. **The chair and room are simulated. This is not for use with a real chair or person.**

![The Stillhand screen: a ring of ticks around the chair](docs/images/moving.jpg)

## The idea: permission that runs out

The motor never gets a lasting "go". It gets permission for 100 milliseconds at a time.

- The safety program renews that permission 50 times a second.
- If renewal stops for any reason, the permission runs out and the motor stops itself.
- The ring on screen shows the real time left. Each tick is one millisecond.

So we do not need the AI, or even the safety program, to fail politely. They can crash or freeze.

| What breaks | What the chair does |
|---|---|
| AI crashes or freezes | The driver keeps control, at a lower speed |
| AI sends wild commands | Each command is held between the lowest and highest thing the hand did in the last quarter second, for driving and turning separately |
| Safety program crashes or freezes | Motor permission runs out. The chair stops |
| Sensors go quiet | The chair stops |
| Joystick goes quiet, or the browser tab closes | The chair stops |
| Motor program crashes or freezes | The simulated wheels get no power, and the guardian restarts it. A real chair would need a separate hardware cutoff for this |
| Another program tries to command the motor | QNX refuses |
| A program fails more than five times in ten seconds | It stays off. Without the AI the chair can still be driven slowly. Without motor, safety, or sensors it stays stopped |

After most stops, the driver must let go of the joystick before the chair moves again.

## For judges

| Criterion | Where to look |
|---|---|
| Technological Implementation | [QNX features and the files that use them](#qnx-features-and-where-to-find-them), [every claim and its test](docs/evidence.md) |
| Design | [Run it](#run-it) and press the fault buttons. [How it looks, and why](docs/identity.md) |
| Potential Impact | [The research](docs/research.md) |
| Innovation & AI Creativity | [The AI](#the-ai), and how it is kept in check in [lib/rules.c](lib/rules.c) |
| Codelab | [Make a Motor That Stops Itself](codelab/motor-that-stops-itself/motor-that-stops-itself.md) |

## Run it

You need Ubuntu 22.04 (WSL is fine) and the free [QNX SDP 8.0](https://www.qnx.com/getqnx), installed here in `~/qnx800`.

```bash
sudo apt install make gcc qemu-system-x86 python3 curl
source ~/qnx800/qnxsdp-env.sh
scripts/boot.sh
```

When you see `CHAIR_READY`, open <http://localhost:8080>. Drive with the arrow keys or drag the joystick. Turn on **Shaky hand**, then try to break it.

Run every test with `scripts/test.sh`. It takes about 30 minutes, because it tries each fault 20 times.

## How it works

Six programs, each with its own user and its own security type:

| Program | Job | Trusted? |
|---|---|---|
| `motor` | Moves only while permission lasts | Yes |
| `safety` | Checks every command. The only one allowed to command the motor | Yes |
| `guardian` | Starts the others, restarts what fails, gives up when that is safer | Yes |
| `world` | Simulated room, chair, and sensors | Test stand-in |
| `intent` | AI that guesses what a shaky hand means | No |
| `panel` | The screen and joystick | No |

The joystick goes to both the AI and the safety program. The AI can only make a suggestion. The safety program ignores it if it is old, broken, or against the driver's direction, and holds it inside what the driver's hand did in the last quarter second.

### QNX features, and where to find them

| Feature | Why we use it | File |
|---|---|---|
| Resource managers | Motor and safety are paths that check every message | [src/motor.c](src/motor.c), [src/safety.c](src/safety.c) |
| Security policy | Only the safety program may command the motor. Even a root program is refused | [image/chair.secpol](image/chair.secpol) |
| Separate channels | Reading motor status never gives a way to command it | [src/motor.c](src/motor.c) |
| Pulses and timers | The fixed check every 20 ms, and permission running out | [src/common.c](src/common.c) |
| Fixed priorities | Motor, then safety, then everyone else | [include/chair_ipc.h](include/chair_ipc.h) |
| Message timeouts | Safety never waits on a program it does not trust | [src/common.c](src/common.c) |
| Process death events | Restarting what fails | [src/guardian.c](src/guardian.c) |
| Limited abilities | The guardian is root, but may only do what its type lists | [image/chair.secpol](image/chair.secpol) |

## The AI

A small neural network that runs on the QNX system itself, with no internet. [train/train.py](train/train.py) trains it on made-up shaky joystick signals. In that test its error (root mean square) was 0.0615. The best simple filter we tried scored 0.0658, and the raw joystick 0.1751. Lower is better. So it is a little better than a filter, on **synthetic data only**. No people took part.

## What it does not do

- It has not been tested on a real chair or by real people. It is not certified.
- A frozen screen program is not detected. The joystick goes quiet, so the chair stops, but someone must restart it.
- The sensors are simulated. They are never wrong, only missing.
- The security rules cover commands between our programs. They do not stop a program from using up the processor or memory.
- The screen program holds one wider network permission, `network/jailroot`. Our network setup refused to open a socket without it. It does not hold the permissions for network admin, raw sockets, or low ports.
- Whoever opens the screen first drives. There is no login. The boot script only offers it to your own computer.

## More

- [What we claim, and the proof](docs/evidence.md)
- [The research behind it](docs/research.md)

Made for the QNX Global Hackathon 2026. Built with AI coding help. MIT license. The [Barlow](https://github.com/jpt/barlow) typeface uses the [SIL Open Font License](panel/barlow-license.txt).
