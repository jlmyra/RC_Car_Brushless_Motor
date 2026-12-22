//********************************************************************************
//*** Winch Control Component ***
//*** Winch motor on controller switch A, with a soft start ***
//*** handleWinch() is called from loop() every pass while a controller is ***
//*** connected; winchStop() is called by emergencyStop() ***
//********************************************************************************

// Full winch speed (0-255).  204 = the old 80 % maximum.
const int WINCH_SPEED = 204;

// Soft start: time to ramp from stopped to WINCH_SPEED.  Longer = gentler on
// the gearbox and the line, slower to take up slack.
const uint32_t WINCH_RAMP_MS = 400;

// The ramp starts here rather than at 0: below about this duty the motor only
// hums, so starting from 0 would just add a dead spot to every pull.
const int WINCH_START_DUTY = 60;

static int      winchDir   = 0;      // 0 stopped, 1 unwind, -1 rewind
static float    winchDuty  = 0;      // duty being output on the active pin
static uint32_t winchLastMs = 0;
static bool     winchNeedsCentre = false;   // set by winchStop(): see below

// Both pins off, ramp state cleared.  Used for the switch at centre, for a
// direction change, and by emergencyStop().
void winchOff() {
  ledcWrite(winchDirection_1, 0);
  ledcWrite(winchDirection_2, 0);
  winchDir  = 0;
  winchDuty = 0;
}

// Called by emergencyStop() (signal lost, critical battery).  After it the
// winch will not move again until switch A has been back to centre, so a
// switch still held when the link comes back does not start the winch on its
// own.  This is the behaviour the old code had by accident; now it is
// deliberate.
void winchStop() {
  winchOff();
  winchNeedsCentre = true;
}

void handleWinch() {
  int want = 0;
  if (ctrl.switchAUp)   want = 1;     // Switch A up   = unwind
  if (ctrl.switchADown) want = -1;    // Switch A down = rewind

  if (want == 0) winchNeedsCentre = false;
  if (winchNeedsCentre) want = 0;

  uint32_t now = millis();
  uint32_t dt  = now - winchLastMs;
  winchLastMs  = now;

  if (want != winchDir) {
    // Any change - stop, or a new direction - cuts the motor at once (the
    // opposite pin is never driven while this one is), then a new direction
    // ramps up from WINCH_START_DUTY.  Stopping is immediate on purpose: the
    // switch at centre means stop now, under load or not.
    winchOff();
    if (want == 0) {
      Serial.println("Winch STOP");
      return;
    }
    winchDir  = want;
    winchDuty = WINCH_START_DUTY;
    Serial.println(want == 1 ? "Winch UNWIND" : "Winch REWIND");
  } else if (winchDir == 0) {
    return;
  } else if (winchDuty < WINCH_SPEED) {
    // dt is capped so a slow loop pass cannot jump the ramp
    winchDuty += (float)(WINCH_SPEED - WINCH_START_DUTY) * min(dt, (uint32_t)50) / WINCH_RAMP_MS;
    if (winchDuty > WINCH_SPEED) winchDuty = WINCH_SPEED;
  }

  if (winchDir == 1) ledcWrite(winchDirection_2, (int)winchDuty);   // unwind on IN2
  else               ledcWrite(winchDirection_1, (int)winchDuty);   // rewind on IN1
}

//********************************************************************************
//*** Winch Control Notes ***
//********************************************************************************
/*
 * Hardware
 * - Winch motor on an H-bridge / dual motor driver, powered from the battery,
 *   not the ESP32.  Common ground between the ESP32 and the driver.
 * - GPIO 26 (winchDirection_1) -> driver IN1: rewind
 * - GPIO 18 (winchDirection_2) -> driver IN2: unwind
 * - PWM 30 kHz, 8-bit (0-255), set up in setup() with ledcAttach().
 *   30 kHz is above hearing, so no whine.
 *
 * Control: switch A on the controller (Toggle A, three positions)
 * - Up     = unwind (let cable out)
 * - Down   = rewind (pull cable in)
 * - Centre = stop
 * The controller sends "up" in pkt.AUX1 and "down" as SW_A_DOWN in
 * pkt.switches; ESPNOW_Receiver.ino turns them into ctrl.switchAUp and
 * ctrl.switchADown.  The switch is on/off, so there is no proportional speed:
 * each direction runs at WINCH_SPEED.
 *
 * Soft start
 * - A new direction starts at WINCH_START_DUTY (60) and ramps to WINCH_SPEED
 *   (204) over WINCH_RAMP_MS (400 ms).
 * - Stopping is immediate.  Going straight from up to down stops the motor,
 *   then ramps the new direction from WINCH_START_DUTY.
 *
 * Safety
 * - The off pin is always written to 0 before the other is driven, so the
 *   driver never sees both inputs on (no shoot-through).
 * - Signal lost or critical battery: emergencyStop() calls winchStop(), which
 *   turns both pins off.  The winch then stays stopped until switch A has
 *   been back to centre, even if the switch is still held when the link
 *   returns.
 *
 * Adjusting
 * - Speed: WINCH_SPEED (0-255).
 * - Gentler or quicker start: WINCH_RAMP_MS.
 * - If the winch hums without turning at the start of a pull, raise
 *   WINCH_START_DUTY; if it jerks, lower it.
 * - Direction backwards: swap winchDirection_1 / winchDirection_2 in the main
 *   sketch, or swap the motor wires.
 */
