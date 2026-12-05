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
`RC_Vehicle_Brushless_Motor.ino`, which is what Arduino requires. The
repository root holds only the notes, README and LICENSE.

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
reads.** They disagree for the Jeep: the struct says `.max = 6800`, the macro
says `MV_servoMax 6600`, and 6600 wins. Collapse these to one source if you
touch the file.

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

**There is no status LED on `esp-now`.** This file used to describe GPIO 2 as
a deliberate exception: an output-only diagnostic that lit when
`emergencyStop()` ran and cleared on reconnect. No such code exists on the
branch — no `pinMode(2, ...)`, no reference to GPIO 2 at all — and
`emergencyStop()` carries a comment saying the PS3 LED and rumble alert were
removed, because the controller beeps on its own and learns about a critical
battery by telemetry. If it is ever wanted back, the old reasoning still holds:
GPIO 2 is a strapping pin, but driven as an output only after boot it cannot
affect boot mode, and it is readable with no serial cable — which matters,
because the car's battery reading shifts when USB is attached.

**The winch is wired but dead.** On `esp-now` the pins are
`winchDirection_1 = 26` and `winchDirection_2 = 18`; the PS3-era
`winchPWMChannel_*` names are gone, and so is the collision with the steering
pin that this file used to warn about. `handleWinch()` is still never called,
and `Winch_Control.ino` says so in a comment at the top. `emergencyStop()` does
drive both winch pins to 0. `bldcChannel = 2` survives as an unused leftover
from the channel-based LEDC API; the code is pin-based now and writes
`bldcPin`.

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
| `Motor_Control.ino` | `BLDC_move()` — sole owner of the ESC |
| `Steering_Control.ino` | servo, with a 2-count change gate |
| `Winch_Control.ino` | defined but never called from the loop |
| `Emergency_Stop.ino` | steering to centre, both winch pins to 0. It does **not** write the ESC — see *The ESC rule* |
| `Battery_Monitor.ino` | sampling, averaging, thresholds |
| `Connection_Handler.ino` | welcome wiggle |
| `Model_Variables.h` | per-vehicle profiles + tuning guide |
| `ESPNOW_Packets.h` | shared packet definitions |

Car serial is 115200.
