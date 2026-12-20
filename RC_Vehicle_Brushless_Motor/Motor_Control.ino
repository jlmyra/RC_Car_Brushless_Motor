//********************************************************************************
//*** Motor Control Component ***
//*** Handles BLDC motor acceleration, deceleration, and turbo mode ***
//********************************************************************************

// --- Reverse protection (every car) ------------------------------------------
// The ESC is bidirectional with no brake/reverse logic of its own, so it will
// drive the motor backwards while the car is still rolling forward.  These keep
// the drivetrain out of that:
//  - Reverse is armed by ONE click of the throttle stick.  It engages only when
//    the stick is pulled back, the arm is live, and the output has sat at
//    neutral for DIR_CHANGE_DWELL_MS.  The arm ends when the stick returns to
//    centre after reversing, when the stick goes forward, or after
//    REV_ARM_TIMEOUT_MS without engaging.
//  - Any change of direction (either way) passes through neutral and waits out
//    the same dwell.  No speed sensor, so time at neutral stands in for "stopped".
//  - Pulling back without reverse is a brake: the output ramps to neutral a bit
//    faster than a coast (BRAKE_GAIN x the vehicle's decel factor), then eases
//    in.  The ESC's own "brake on stop" should stay OFF - that is the sudden stop.
const unsigned long DIR_CHANGE_DWELL_MS = 500;   // neutral time before reversing direction
const unsigned long REV_ARM_TIMEOUT_MS  = 3000;  // an unused arm lapses after this
const int           NEUTRAL_BAND        = 40;    // PWM counts (~12 us) counted as neutral
const float         BRAKE_GAIN          = 1.5;   // braking ramp vs. coasting ramp
const float         BRAKE_FACTOR_MAX    = 0.30;

// (no helper function taking Gear: the IDE would prototype it above the enum)
enum Gear { GEAR_NEUTRAL, GEAR_FWD, GEAR_REV };
static const char* const GEAR_NAMES[] = {"NEUTRAL", "FWD", "REV"};

void BLDC_move() {
  static Gear gear = GEAR_NEUTRAL;
  static Gear lastDir = GEAR_NEUTRAL;      // direction of the last drive, until settled
  static bool revArmed = false;
  static bool lastClick = false;
  static unsigned long armedAt = 0;
  static unsigned long neutralSince = 0;

  // Fixed time-step updates for consistent behavior
  unsigned long currentTime = millis();
  if (currentTime - lastUpdateTime < UPDATE_INTERVAL) {
    return; // Not time to update yet
  }
  lastUpdateTime = currentTime;
  
  // Read joystick input
  leftJoystickPos = ctrl.ly;      // -128 (full forward) .. 127 (full reverse)
  bool turboMode = ctrl.turbo;     // Left shoulder button
  bool fwdCmd  = leftJoystickPos <= -6;
  bool backCmd = leftJoystickPos >= 6;

  // Arm reverse on a click (rising edge); let an unused arm lapse
  if (ctrl.revClick && !lastClick) {
    revArmed = true;
    armedAt = currentTime;
    Serial.println("Motor: reverse armed");
  }
  lastClick = ctrl.revClick;
  if (revArmed && gear != GEAR_REV && (fwdCmd || currentTime - armedAt > REV_ARM_TIMEOUT_MS)) {
    revArmed = false;
  }

  // Has the output been at neutral long enough to change direction?
  bool atNeutral = fabsf(bldcSmoothSpeed - bldcStopSpeed) <= NEUTRAL_BAND;
  if (!atNeutral) neutralSince = currentTime;
  bool settled = atNeutral && (currentTime - neutralSince >= DIR_CHANGE_DWELL_MS);
  if (settled) lastDir = GEAR_NEUTRAL;

  // Gear changes
  Gear before = gear;
  switch (gear) {
    case GEAR_FWD:
      if (!fwdCmd) gear = GEAR_NEUTRAL;
      break;
    case GEAR_REV:
      if (!backCmd) { gear = GEAR_NEUTRAL; revArmed = false; }   // centre ends the arm
      break;
    case GEAR_NEUTRAL:
      if (fwdCmd && lastDir != GEAR_REV) gear = GEAR_FWD;
      else if (backCmd && revArmed && lastDir != GEAR_FWD) gear = GEAR_REV;
      break;
  }
  if (gear != GEAR_NEUTRAL) lastDir = gear;
  if (gear != before) {
    Serial.printf("Motor: %s -> %s\n", GEAR_NAMES[before], GEAR_NAMES[gear]);
  }

  // Target speed for the gear
  if (gear == GEAR_FWD) {
    // Turbo uses the full range; normal mode is limited for better control
    bldcTargetSpeed = map(leftJoystickPos, -128, 0, turboMode ? bldcFwdMax : bldcFwdMaxSlow, bldcStopSpeed);
  } else if (gear == GEAR_REV) {
    bldcTargetSpeed = map(leftJoystickPos, 0, 128, bldcStopSpeed, bldcRevMinSlow);
  } else {
    bldcTargetSpeed = bldcStopSpeed;
  }
  
  // Exponential smoothing, chosen by direction of change relative to neutral
  // (the old code picked "decel" whenever the PWM value fell, which made
  // reverse speed up with the decel factor).
  float fromStop   = bldcSmoothSpeed - bldcStopSpeed;
  float targetFrom = bldcTargetSpeed - bldcStopSpeed;
  bool speedingUp  = (fabsf(targetFrom) > fabsf(fromStop)) && (targetFrom * fromStop >= 0);
  bool braking     = (gear == GEAR_NEUTRAL) &&
                     ((fromStop > 0 && backCmd) || (fromStop < 0 && fwdCmd));
  float smoothFactor;
  if (fabsf(bldcTargetSpeed - bldcSmoothSpeed) < 50) {
    smoothFactor = 0.05;               // close to target: ease in, no snap at the end
  } else if (speedingUp) {
    smoothFactor = ACCEL_SMOOTH_FACTOR;
  } else if (braking) {
    smoothFactor = min(BRAKE_FACTOR_MAX, DECEL_SMOOTH_FACTOR * BRAKE_GAIN);
  } else {
    smoothFactor = DECEL_SMOOTH_FACTOR;
  }
  
  // Exponential smoothing formula: new = old + factor * (target - old)
  bldcSmoothSpeed += smoothFactor * (bldcTargetSpeed - bldcSmoothSpeed);
  
  // Convert to integer for PWM output
  int outputSpeed = (int)bldcSmoothSpeed;
  
  // Apply start boost for low speeds in forward direction
  // Helps overcome initial motor friction and get moving smoothly
  if (gear == GEAR_FWD && (leftJoystickPos >= -15) && (outputSpeed > bldcStopSpeed)) {
    outputSpeed += bldcStartBoost;
  }
  
  // Safety limits - constrain to valid PWM range
  outputSpeed = constrain(outputSpeed, bldcRevMin, bldcFwdMax);
  
  // Write PWM signal to ESC
  ledcWrite(bldcPin, outputSpeed);
  
  // Update current speed for next iteration
  bldcCurrentSpeed = outputSpeed;
  
  // Debug output - print motor status every second when moving
  static unsigned long lastDebug = 0;
  if (millis() - lastDebug > 1000 && leftJoystickPos != 0) {
    lastDebug = millis();
    Serial.print("Motor: Joy=");
    Serial.print(leftJoystickPos);
    Serial.print(" Target=");
    Serial.print((int)bldcTargetSpeed);
    Serial.print(" Speed=");
    Serial.print(outputSpeed);
    if (turboMode) Serial.print(" [TURBO]");
    Serial.println();
  }
}

//********************************************************************************
//*** Motor Tuning Notes ***
//********************************************************************************
/*
 * The motor control uses exponential smoothing for natural feeling acceleration.
 * 
 * Key Parameters (set in Model_Variables.h per vehicle):
 * 
 * 1. ACCEL_SMOOTH_FACTOR (0.05 to 0.30)
 *    - Controls how quickly speed increases
 *    - Higher = faster acceleration, more aggressive
 *    - Lower = slower acceleration, smoother
 *    - Adjust based on vehicle weight and gearing
 * 
 * 2. DECEL_SMOOTH_FACTOR (0.05 to 0.20)
 *    - Controls how quickly speed decreases
 *    - Higher = faster stopping, more responsive
 *    - Lower = coasting deceleration, momentum-preserving
 *    - Adjust based on desired stopping behavior
 * 
 * 3. bldcStartBoost (0 to 100)
 *    - Extra power at low speeds to overcome friction
 *    - Higher = easier to get moving from stop
 *    - Lower = smoother start but may not move easily
 *    - Adjust based on motor/gear friction
 * 
 * Speed Ranges:
 * - bldcStopSpeed = 4915 (1500μs, neutral)
 * - bldcRevMin = 3441 (1000μs, full reverse)
 * - bldcFwdMax = 6554 (2000μs, full forward)
 * - bldcRevMinSlow = 4096 (1250μs, limited reverse - the only reverse range used)
 * - bldcFwdMaxSlow = 5898 (1800μs, limited forward for normal mode)
 * 
 * Turbo Mode:
 * - Activated by holding L1 button
 * - Uses full speed range (bldcFwdMax instead of bldcFwdMaxSlow)
 * - Same acceleration parameters apply
 */
