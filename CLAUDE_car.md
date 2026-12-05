# Project Instructions for Claude Code

## Project Overview

ESP32 brushless RC car, driven over ESP-NOW by the gamepad controller in the
`New_FPV_TRANSMITTER_Code-MultiWii_ESP32-ESPNOW` repo.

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

**The live project is the folder containing `ESPNOW_Receiver.ino` and
`ESPNOW_Packets.h`.** Eleven files, main sketch `RC_Vehicle_Brushless_Motor.ino`.

**The folder must be renamed to match the main sketch.** It has shipped as
`RC_Car_Brushless_Motor` with `RC_Vehicle_Brushless_Motor.ino` inside, which
Arduino rejects. Rename the *folder*. If the IDE offers to create a sketch
folder for you, decline — it moves one file and strands the other ten.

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

`emergencyStop()` handles steering, the winch and the status LED only.

Motor comes to rest in about 300 ms from half throttle, settled by 1.5 s.

## Pins

| Function | GPIO | Notes |
|---|---|---|
| Steering servo | 4 | 50 Hz, 16-bit LEDC |
| Motor ESC | 25 | 50 Hz, 16-bit LEDC |
| Winch direction 1 / 2 | 26 / 18 | 30 kHz, 8-bit LEDC |
| Battery sense | 32 | ADC1, divider per vehicle profile |
| Status LED | 2 | onboard blue LED |

**GPIO 2 is a strapping pin and the controller repo's guidance says to avoid
it.** It is used here deliberately, as an output only, driven after boot. At
reset the pin goes high-impedance before any code runs, so it cannot affect boot
mode. It lights when `emergencyStop()` runs and clears when a controller
reconnects — a diagnostic readable with no serial cable, which matters because
the car's battery reading shifts when USB is attached.

`winchPWMChannel_1 = 4` and `winchPWMChannel_2 = 5` are leftovers from the PS3
version and collide with the steering pin. Nothing in the ESP-NOW loop uses
them — `handleWinch()` is not called — but don't start using them without
renaming.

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
| `Winch_Control.ino` | not called from the loop |
| `Emergency_Stop.ino` | steering, winch, status LED — not the motor |
| `Battery_Monitor.ino` | sampling, averaging, thresholds |
| `Connection_Handler.ino` | welcome wiggle |
| `Model_Variables.h` | per-vehicle profiles + tuning guide |
| `ESPNOW_Packets.h` | shared packet definitions |

Car serial is 115200.
