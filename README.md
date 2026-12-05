# RC Vehicle Control System - ESP-NOW branch (v3.0)

> **This `esp-now` branch drives the car from the ESP-NOW gamepad controller instead of a
> PS3 controller.** The `main` branch is unchanged and still uses the PS3 controller;
> its documentation is in [README_PS3.md](README_PS3.md) and none of it applies here.
> A plain `git clone` lands you on `main` — check out `esp-now` first.

## Where the code is

**Open `RC_Vehicle_Brushless_Motor/`, not this folder.** The sketch folder is one
level down and its name matches the main sketch `RC_Vehicle_Brushless_Motor.ino`,
which is what Arduino requires. This folder holds only the README, notes and LICENSE.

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
- Winch now uses switch A (up = unwind, down = rewind). It is still not called from
  `loop()`; add `handleWinch();` for the winch car.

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
| Left stick up / down | Forward / reverse (dead zone ±5) |
| Left shoulder | Turbo (was L1) |
| Right stick left / right | Steering |
| Switch A up / down | Winch unwind / rewind (winch car only) |
