# What we claim, and the proof

Each line names the test that checks it. Run them all with `scripts/test.sh`. Numbers count checks of our own program. They do not measure QNX.

| Claim | Proof |
|---|---|
| Safety rules hold for random and bad input | `tests/host/test_safety.c`: 302,982 checks |
| The simulated room and its sensors are right | `tests/host/test_sim.c`: 42 checks |
| The AI in C matches the trained one | `tests/host/test_intent.c`: 401 checks |
| The AI is a little better than a filter, on made-up data | `train/train.py` writes `train/result.json` |
| Motor permission runs out; bad commands stop the motor | `tests/target/motortest.c`: 174 checks on QNX |
| Only the safety program can command the motor, even root cannot | `systemtest.c`: `even_root_cannot_command`, `break_in_refused` |
| A crashed, frozen, or wild AI never causes a collision | `ai_killed`, `ai_hung`, `ai_rogue`, 20 tries each |
| The motor stops if the safety program crashes or freezes | `safety_killed`, `safety_hung`, 20 tries each |
| A joystick held through a restart does not move the chair | Same two tests |
| Lost sensors or joystick stop the chair | `sensors_hung`, `sensors_killed`, `driver_goes_silent`, 20 tries each |
| The AI stays inside what the hand did, and a turn stays a turn | `tests/host/test_safety.c`, `ai_rogue` |
| One broken joystick value does not stop the AI from working | `bad_stick_then_silence` |
| A crashed or frozen motor program is safe | `motor_killed`, `motor_hung`, 20 tries each |
| A program that keeps failing stays off | `repeated_crashes_give_up` |
| A closed tab stops the chair; a second screen cannot drive; bad network data is refused | `tests/target/paneltest.py`: 49 checks on QNX |

The full fault test ran 3,797 checks with none failing. The count changes a little between runs, because some tests check repeatedly until something recovers.

We use `QEMU` with a simulated chair. We have no results from a real chair.
