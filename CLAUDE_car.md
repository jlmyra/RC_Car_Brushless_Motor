# Project Instructions for Claude Code

## Project Overview

ESP32 brushless RC car, driven over ESP-NOW by the gamepad controller in the
`ESPNOW_Gamepad_Controller` repo (`~/Documents/GitHub/ESPNOW_Gamepad_Controller`,
branch `main`). That repo holds the controller firmware, its CAD sources under
`cad/`, and the wiring chart under `docs/`.

- **Board:** ESP32 (classic dev board)
- **Framework:** Arduino (ESP32 Core 3.0.7+) — uses the 3.x pin-based LEDC API
- **Protocol:** ESP-NOW, no pairing, no MAC addresses entered anywhere

## Read this before opening the project

**There is an older `RC_Vehicle_Brushless_Motor_PS4` folder. Do not use it.**
It is the pre-ESP-NOW Bluetooth version and it is half-migrated: the main sketch
calls `setupMotor`, `updateWinch`, `performEmergencyStop`, while its own modules
define `BLDC_move`, `handleWinch`, `emergencyStop`, and the modules reference
globals the main sketch never declares. It does not compile and it is not worth
repairing.

**The live project is the `esp-now` branch, not `main`.** `main` is still the
pre-ESP-NOW PS3 version (HEAD `5e8962b`, Nov 2025): no `esp_now` anywhere, PS3
calls in six files, and three different functions writing the ESC pin. A plain
`git clone` lands you there. Check out `esp-now` first.

**Open `RC_Vehicle_Brushless_Motor/`, not the repository root.** The sketch
folder is one level down and its name matches the main sketch
`RC_Vehicle_Brushless_Motor.ino`, which is what Arduino requires.

Repository layout (21 Dec 2026):

```
RC_Car_Brushless_Motor/                     (branch esp-now)
├── RC_Vehicle_Brushless_Motor/             the car sketch
├── RC_Brushless_Motor_Steering_Calibration/  steering calibration sketch,
│                                           with an identical Model_Variables.h
├── tools/sync_model_variables.sh           compare / copy the two copies
├── .githooks/pre-commit                    refuses a commit while they differ
├── README.md, README_PS3.md, QUICK_START.md, CLAUDE_car.md, LICENSE
```

`QUICK_START.md` is from the PS3 era and stale; `README_PS3.md` is kept as
reference for the PS3 `main` branch. Every car is brushless now, so the old
separate `RC_Brushed_Motor_Steering_Calibration` repo is retired.

This was sorted out on 5 Dec 2026 (commit `e44d6b1`). Until then the ten
sources sat at the repository root *as well*, tracked in two places at once,
under a folder named `RC_Car_Brushless_Motor` that Arduino rejected. If you
are looking at a clone where `.ino` files appear at the root, it predates that
commit — fetch rather than trying to reconcile the two copies by hand.

## Vehicle selection

Exactly one `#define` uncommented at the top of `Model_Variables.h`:
`VEHICLE_SAKURA`, `VEHICLE_JEEP`, or `VEHICLE_LANDY`. A validation block raises
`#error` if none is selected.

**Each profile is written twice** — once as a `VehicleConfig` struct and again
as `MV_` macros marked "legacy defines". **The macros are what the running code
reads.** Keep the two in step; collapse them to one source if you touch the
file.

Steering values come from the calibration sketch in
`RC_Brushless_Motor_Steering_Calibration/`, beside the car sketch (moved in
from its own repo, `RC_Brushed_Motor_Steering_Calibration`, on 21 Dec 2026).
It keeps an identical copy of this file, because Arduino only includes from a
sketch's own folder. After calibrating, `tools/sync_model_variables.sh cal`
copies it to the car; with no argument the script just compares. The
pre-commit hook in `.githooks/` refuses a commit while the copies differ -
it needs `git config core.hooksPath .githooks` once per clone. Sakura
recalibrated 17 Dec 2026; Jeep and Landy 21 Dec 2026. The Jeep is the one
selected in the repo.

**Steering maps in two halves through `steerMid`** (21 Dec 2026): -128 ->
`steerMin`, 0 -> `steerMid`, 127 -> `steerMax`. It used to be one straight map
from min to max, which put stick centre at their midpoint - 4915 against the
Sakura's calibrated 4951. So `MV_servoMid` is now the stick's centre too.

**Welcome wiggle** writes the servo on every pass of each step. It used to
write only when `elapsed == 0`, which missed whenever the loop did not land on
that exact millisecond, and the servo then never moved.

## The ESC rule

**`BLDC_move()` is the only function that may write the ESC pin.** Nothing else
writes GPIO 25, including `emergencyStop()`.

**Never write the ESC a single-frame step to neutral.** This was a real failure:
`emergencyStop()` used to slam `bldcStopSpeed` straight to the pin, and the ESC
ignored it and held its last throttle — so the car kept driving at speed when
the transmitter was switched off. The identical value arriving as a *ramp*, which
is what `BLDC_move()` produces, stops the motor every time.

So the failsafe works by letting `BLDC_move()` keep running with `ctrl.ly` at
zero, which `espnowService()` guarantees whenever the link is down. The loop
calls `BLDC_move()` in the connected, disconnected and battery-critical branches
for exactly this reason. Resetting `bldcSmoothSpeed` anywhere would defeat it,
because the ramp needs somewhere to ramp from.

Motor comes to rest in about 300 ms from half throttle, settled by 1.5 s.

### Verified in the code

Checked on `esp-now` at `a62e1fb` (5 Dec 2026): the code matches the rule.
`emergencyStop()` does not touch the ESC, and carries a comment block saying
why. `BLDC_move()` is called in the disconnected and battery-critical branches
as well as the connected one. `bldcSmoothSpeed` is initialised once and never
reset. The only write to `bldcPin` outside `BLDC_move()` is the arming write in
`setup()`.

**A stale clone will not have this.** `origin/esp-now` sat a month behind at
`bb01a99` (15 Nov), and on that commit the rule was violated outright:
`emergencyStop()` wrote the ESC directly and reset all three speed variables,
and `BLDC_move()` was only called while connected. If you clone fresh and the
comment block at the top of `emergencyStop()` is missing, you have the old one
— don't fly it, and don't "fix" this file to match it.

## Pins

| Function | GPIO | Notes |
|---|---|---|
| Steering servo | 4 | 50 Hz, 16-bit LEDC |
| Motor ESC | 25 | 50 Hz, 16-bit LEDC |
| Winch direction 1 / 2 | 26 / 18 | 30 kHz, 8-bit LEDC |
| Battery sense | 32 | ADC1, divider per vehicle profile |

**Status LED on GPIO 2** (`statusLedPin`): lit by `emergencyStop()`, cleared
when a controller reconnects. GPIO 2 is a strapping pin, but driven as an
output only after boot it cannot affect boot mode, and it is readable with no
serial cable — which matters, because the car's battery reading shifts when
USB is attached.

**Winch, switch A** (up = unwind on GPIO 18, down = rewind on GPIO 26, centre =
stop). `handleWinch()` runs every loop pass while connected. Soft start: each
pull ramps from `WINCH_START_DUTY` 60 to `WINCH_SPEED` 204 over `WINCH_RAMP_MS`
400; stopping is immediate. `emergencyStop()` calls `winchStop()`, after which
the winch stays off until switch A has been back to centre (chosen 21 Dec 2026
over auto-resume). `bldcChannel = 2` survives as an unused leftover from the
channel-based LEDC API; the code is pin-based now and writes `bldcPin`.

## Reverse protection (every car)

The ESC is bidirectional with no brake/reverse logic, so `BLDC_move()` keeps a
gear state: reverse is armed by one click of the left stick (`ctrl.revClick`
from `SW_CLICK_L`) and engages only when the stick is pulled back, the arm is
live and the output has sat at neutral for `DIR_CHANGE_DWELL_MS` (500). The arm
lapses after `REV_ARM_TIMEOUT_MS` (3000) or on forward stick. Any direction
change passes through neutral and waits the same dwell. Pulling back without
reverse is a brake: a ramp to neutral at `BRAKE_GAIN` (1.5) x the decel factor.
Keep the ESC's own brake-on-stop OFF. Bench-tested 20 Dec 2026.

## Timings

| Constant | Value | Meaning |
|---|---|---|
| `ESPNOW_FAILSAFE_MS` | 250 | no packet for this long → stop |
| `TELEMETRY_INTERVAL_MS` | 100 | ack rate back to the controller |
| `BEACON_INTERVAL_MS` | 1000 | "I am here" broadcast |
| `ESPNOW_LOCK_RELEASE_MS` | 3000 | free the car for another controller |
| `UPDATE_INTERVAL` | 20 | motor control step |

The car locks to the first controller it hears and ignores all others until the
lock releases. The controller waits 5 s before blaming another controller,
deliberately longer than the 3 s release.

## Battery

2S thresholds: good above 7.3 V, low warning below 6.7 V, **critical below
6.5 V and it latches** — the car stops and stays stopped until the pack is
changed, returning early from the loop on every pass. It won't even do its
welcome wiggle.

**Known issue, unresolved:** the car's battery reading shifts when USB is
connected, enough that the controller reports a low battery. Until that's
understood, the car's battery telemetry is not fully trusted and the serial
monitor can't be used with the pack in.

## Packet contract

`ESPNOW_Packets.h` must stay byte-identical with the controller repo's copy.
Sizes are frozen by `static_assert` because the MultiWii drone parses the same
bytes, and the three packet types are told apart by length. Cars set
`ACK_IS_CAR` so the controller knows how to read the flags; the four attitude
fields are drone-only and cars send zero in them.

## Files

| File | Purpose |
|------|---------|
| `RC_Vehicle_Brushless_Motor.ino` | main sketch, globals, setup, loop |
| `ESPNOW_Receiver.ino` | receive callback, telemetry, beacon, controller lock |
| `Motor_Control.ino` | `BLDC_move()` — sole owner of the ESC; reverse protection |
| `Steering_Control.ino` | servo: stick mapped in two halves through `steerMid`, 2-count change gate |
| `Winch_Control.ino` | winch on switch A, soft start; `winchStop()` for the emergency stop |
| `Emergency_Stop.ino` | steering to centre, `winchStop()`, status LED on. It does **not** write the ESC — see *The ESC rule* |
| `Battery_Monitor.ino` | sampling, averaging, thresholds |
| `Connection_Handler.ino` | welcome wiggle (writes the servo every pass of each step) |
| `Model_Variables.h` | per-vehicle profiles + tuning guide; identical copy in the calibration sketch |
| `ESPNOW_Packets.h` | shared packet definitions |
| `../RC_Brushless_Motor_Steering_Calibration/` | steering calibration sketch: marks ends and centre, prints 16-bit counts for `Model_Variables.h` |
| `../tools/sync_model_variables.sh` | no argument: compare the two `Model_Variables.h`; `cal`: calibration copy to the car; `car`: the reverse |

Car serial is 115200.

## Controller side

The car's controls (stick, turbo, reverse click, switch A for the winch) come
from the `ESPNOW_Gamepad_Controller` firmware, one sketch for every controller
since 21 Dec 2026. Tilt steering is built in there and replaces the right stick
X (`pkt.roll`) while the right index switch is held, so the car needs nothing
for it.
