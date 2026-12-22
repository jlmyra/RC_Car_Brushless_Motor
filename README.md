# RC Vehicle Control System - ESP-NOW branch (v3.0)

> **This `esp-now` branch drives the car from the ESP-NOW gamepad controller instead of a
> PS3 controller.** The `main` branch is unchanged and still uses the PS3 controller;
> its documentation is in [README_PS3.md](README_PS3.md) and none of it applies here.
> A plain `git clone` lands you on `main` — check out `esp-now` first.

## Where the code is

**Open `RC_Vehicle_Brushless_Motor/`, not this folder.** The sketch folder is one
level down and its name matches the main sketch `RC_Vehicle_Brushless_Motor.ino`,
which is what Arduino requires.

**`RC_Brushless_Motor_Steering_Calibration/`** beside it is the steering
calibration sketch (see its `README_CALIBRATION.md`); open it on its own the
same way. It carries an identical copy of `Model_Variables.h`, since Arduino
only includes from a sketch's own folder:

- after calibrating: `tools/sync_model_variables.sh cal` copies it to the car
- `tools/sync_model_variables.sh` alone just checks they match
- `.githooks/pre-commit` refuses a commit while they differ. Turn it on once
  per clone: `git config core.hooksPath .githooks`

Until commit `e44d6b1` the ten sources also sat here at the root, tracked in two
places at once. If you have a clone with `.ino` files at the top level, it predates
that commit — fetch rather than trying to reconcile the two copies by hand.

The controller that drives this car is a separate repository,
[`ESPNOW_Gamepad_Controller`](https://github.com/jlmyra/ESPNOW_Gamepad_Controller),
on its `main` branch. `ESPNOW_Packets.h` must stay byte-identical between the two.

## What changed on this branch

- `ESPNOW_Receiver.ino` (new): receives controller packets, sends battery and status back.
- `ESPNOW_Packets.h` (new): packet format, shared with the controller and the drone.
- PS3 library removed. Motor, steering, battery and per-vehicle tuning are unchanged.
- Failsafe: no packet for 250 ms = emergency stop (motor neutral, steering centred).
- Critical battery (< 6.5 V) now stops the car and keeps it stopped until the battery is
  replaced. The old `delay(5000)` there tripped the 3 s watchdog and rebooted the car.
- Low-battery LEDs/rumble replaced by a warning flag the controller beeps for.
- The battery is now sampled all the time, not only while a controller is connected.
- Winch uses switch A (up = unwind, down = rewind, centre = stop), called from `loop()`. Soft start: each pull ramps from duty 60 to 204 over 400 ms (`WINCH_START_DUTY`, `WINCH_SPEED`, `WINCH_RAMP_MS` in `Winch_Control.ino`); stopping is immediate. After a signal drop or critical battery the winch stays off until switch A has been back to centre.
- Reverse protection (see below): reverse needs a click of the throttle stick, and
  every change of direction passes through neutral first.

## Setup

1. Select your vehicle in `Model_Variables.h` as before and upload.
2. Switch the car on. It announces its name over ESP-NOW once a second.
3. Turn the controller on. It starts on its Connect screen and lists the cars it
   hears. Select this car with OK. The steering wiggles when connected.

No MAC addresses are entered anywhere. The car is driven by the first controller that
selects it and shows as "in use" on the other controllers. When its controller has
been silent for 3 seconds (`ESPNOW_LOCK_RELEASE_MS`) the car is free again.

## Controls

| Control | Action |
|---|---|
| Left stick up | Forward (dead zone ±5) |
| Left stick down | Brake to neutral; reverse only once armed |
| Left stick click | Arm reverse (one click) |
| Left shoulder | Turbo (was L1) |
| Right stick left / right | Steering |
| Switch A up / down | Winch unwind / rewind (winch car only) |

## Reverse protection

The ZMR 30A ESC runs BLHeli_S in bidirectional mode: centre throttle is stop, above is
forward, below is reverse, with no brake-then-reverse logic of its own. Pulled straight
back, it drives the motor backwards while the car is still rolling forward, which is
hard on the gearbox. `BLDC_move()` in `Motor_Control.ino` now guards against that, for
every car:

- **Reverse is armed by one click of the throttle (left) stick.** It engages when the
  stick is pulled back, the arm is live, and the output has sat at neutral for
  `DIR_CHANGE_DWELL_MS` (500 ms). From a standstill that is immediate.
- **The arm ends** when the stick returns to centre after reversing, when the stick goes
  forward, or after `REV_ARM_TIMEOUT_MS` (3 s) unused.
- **Pulling back without arming is a brake:** the output ramps to neutral a little faster
  than a coast (`BRAKE_GAIN` × the vehicle's `decelFactor`), then eases in. It never
  reverses.
- **Reverse to forward is protected the same way** - through neutral, then the dwell.
- **Reverse stays capped** at `bldcRevMinSlow` (1250 µs, about half power).
- **No speed sensor:** time at neutral after the ramp stands in for "stopped".

The constants are at the top of `Motor_Control.ino`. The serial monitor logs
`Motor: reverse armed` and each gear change (`Motor: FWD -> NEUTRAL`).

Leave the ESC's **Brake on stop** (BLHeliSuite) **off**: it stops the motor abruptly at
neutral, the shock this is meant to avoid. The firmware supplies the gentle braking.

The smoothing also picks the accel or decel factor by direction relative to neutral
now; before, reverse sped up with the decel factor.

The controller needs no change: it already sends the stick click (`SW_CLICK_L`).

**Status:** written and simulated, not yet bench-tested. Test with the wheels off the
ground first.
