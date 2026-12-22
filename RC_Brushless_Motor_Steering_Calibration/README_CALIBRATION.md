# Steering Servo Calibration Tool

A separate sketch, in its own folder of the car repo, for finding the steering
endpoints of the ESP-NOW RC car (`RC_Car_Brushless_Motor`, `esp-now` branch).
Open this folder in the Arduino IDE on its own, as with the car sketch. It drives the servo exactly the way
the car does and prints the values ready to paste into the car's
`Model_Variables.h`.

## Units: counts, not microseconds

The car drives the servo with `ledcAttach(4, 50, 16)` and `ledcWrite()`, so every
steering value in `Model_Variables.h` is a **16-bit timer count at 50 Hz**:

```
counts = us x 65536 / 20000        1 us = 3.2768 counts
1000 us = 3277    1500 us = 4915    2000 us = 6554
```

The tool shows microseconds while you work and prints **counts** to paste, with
the microseconds as a comment. (The previous version printed microseconds as
`MV_servoMin 1225`; pasted into the car that is a 374 us pulse.)

## Requirements

- MH-ET LIVE ESP32 MiniKit, servo signal on GPIO 4, servo powered from the car's
  BEC (not the ESP32's 3.3 V)
- Arduino IDE with the **ESP32 core 3.x** (the same core the car uses)
- No libraries - it uses the core's own `ledc` functions, as the car does

## Model_Variables.h

The tool includes its own copy of the car's `Model_Variables.h` (Arduino only
includes from a sketch's own folder) and starts from the selected vehicle's
current endpoints. **Select the vehicle you are calibrating** in that copy, the
same way as in the car.

The two copies are kept identical:
- After calibrating, paste the new values into this copy, then run
  `tools/sync_model_variables.sh cal` from the repo root to copy it to the car.
  (`... car` copies the other way.)
- `tools/sync_model_variables.sh` with no argument just says whether they match.
- A pre-commit check (`.githooks/pre-commit`) refuses a commit while they
  differ, from GitHub Desktop too.

## Using it

Serial Monitor at **115200 baud**, line ending **Newline**. Every command needs
Enter.

1. Upload. The servo moves to the vehicle's current centre.
2. Step toward full left with `-` / `+` (10 us) or `<` / `>` (50 us), or type a
   value. Stop when the wheels just reach their stop - **not** when the servo
   starts to strain. Press `l`.
3. Do the same for full right and press `r`.
4. Set the wheels straight ahead and press `m`.
5. `s` prints the summary and the values to paste.
6. `t` runs a slow sweep over the saved values.
7. `w` runs the car's connection wiggle at full speed, max-mid-min-mid at 500 ms
   each, as `Connection_Handler.ino` does. This is the move that stalled the
   Jeep's servo and browned the ESP32 into a reboot loop; if the board survives
   it here, the endpoints are safe.
8. Paste both the `.steering` block and the `MV_servo` macros into the car's
   `Model_Variables.h`. The running code reads the macros; keep the two in step.

| Command | Action |
|---|---|
| `1500` | Go to 1500 us (moves at 500 us/s, within the limits) |
| `+` / `-` | 10 us |
| `>` / `<` | 50 us |
| `l` / `r` | Mark full left / full right |
| `m` | Mark straight ahead |
| `c` | Go to the marked centre |
| `s` | Summary and values to paste |
| `t` | Slow test sweep over the saved values |
| `w` | The car's connection wiggle, full speed |
| `u` | Unlock the wide range, 600-2400 us |
| `h` / `?` | Help |

## Safety built in

- **Narrow range until you ask.** 900-2100 us by default; `u` widens it to
  600-2400 us.
- **No jumps.** Every move ramps at 500 us/s, so a mistyped number cannot slam
  the steering into a stop. Only `w` moves at full speed, on purpose.
- **Backed-off endpoints.** The saved ends sit 25 us inside where you marked
  them, so the servo never holds against its stop.

## What the summary tells you

- **min / max / inverted.** You mark left and right by where the wheels point;
  the tool sorts them into the car's `min` and `max` and works out `inverted`.
  Without inversion the car maps stick-left to `min`; inverted, to `max`. It
  warns if `inverted` differs from the vehicle's current setting.
- **Centre offset.** The car maps the stick linearly from `min` to `max`, so
  stick-centre lands on the midpoint; `mid` is used only for centring at boot
  and in the connection wiggle. If straight ahead is more than 10 us off the
  midpoint, the tool says so, because the car will pull that way. Fix it at the
  servo horn, or move one end so the midpoint falls on straight ahead.
- **Small travel.** Under 300 us of travel it suggests checking the horn and
  linkage.

## Troubleshooting

- **Servo doesn't move:** signal on GPIO 4, servo powered, servo ground common
  with the ESP32.
- **Board resets during `w`:** the servo is stalling at an end. Pull that end in
  50 us and try again; check the BEC can supply the stall current.
- **Wheels don't centre:** take the horn off, `c` to the centre, refit the horn
  pointing straight, and re-mark.
- **Commands do nothing:** set the Serial Monitor line ending to Newline.
