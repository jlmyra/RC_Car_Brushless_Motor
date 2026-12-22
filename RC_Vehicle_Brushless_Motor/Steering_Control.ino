//********************************************************************************
//*** Steering Control Component ***
//*** Handles servo steering from right joystick ***
//********************************************************************************

void handleSteering() {
  
  // Read right stick X position (-128 = full left, 127 = full right)
  int x_position = ctrl.rx;

  // Only update when the stick has moved more than 2 since the last write
  // (dead zone to avoid jitter; steerLastRx = 9999 forces an update)
  if (abs(x_position - steerLastRx) > 2) {
    steerLastRx = x_position;

    // Invert direction if servo is mounted backwards (-128 would become +128,
    // one past full right, so clamp it)
    if (steerInverted) {
      x_position = constrain(-x_position, -128, 127);
    }

    // Map each half of the stick separately through the calibrated centre:
    //   -128 → steerMin,  0 → steerMid,  127 → steerMax
    // A single straight map from min to max put stick centre at their
    // midpoint, which is not steerMid when the servo's centre is off-middle
    // (Sakura: 4915 against a calibrated 4951).
    if (x_position < 0) steerJoystickPos = map(x_position, -128, 0, steerMin, steerMid);
    else                steerJoystickPos = map(x_position, 0, 127, steerMid, steerMax);
    
    // Write PWM signal to steering servo
    ledcWrite(steerPin, steerJoystickPos);
    
    // Debug output
    Serial.print("Steering: ");
    Serial.print(x_position);
    Serial.print(" → PWM: ");
    Serial.println(steerJoystickPos);
  }
}

//********************************************************************************
//*** Steering Calibration Notes ***
//********************************************************************************
/*
 * Steering
 *
 * - Right stick X (ctrl.rx, -128 .. 127) maps onto the servo pulse, a 16-bit
 *   LEDC count at 50 Hz (count = microseconds x 65536 / 20000; 1500 us =
 *   4915), in two halves: full left -128 -> steerMin, centre 0 -> steerMid,
 *   full right 127 -> steerMax.  So stick centre is the calibrated centre
 *   even when it is not halfway between min and max.
 * - steerInverted (MV_servoInverted) negates the stick first, for a servo
 *   mounted backwards - cleaner than swapping min and max.
 * - A new value is written only when the stick moves more than 2 counts
 *   (steerLastRx), to stop jitter.  steerLastRx = 9999 forces the next write;
 *   emergencyStop() and the end of the welcome wiggle use that.
 * - steerMid is also where emergencyStop() and the welcome wiggle centre it.
 *
 * Calibration
 * - Use the RC_Brushless_Motor_Steering_Calibration sketch (beside this one): it
 *   drives the servo, marks the left and right ends and the centre, and
 *   prints the counts to paste in.
 * - The values live per vehicle in Model_Variables.h: MV_servoMin,
 *   MV_servoMid, MV_servoMax and MV_servoInverted.  Those macros are what the
 *   code reads; keep the VehicleConfig struct in step with them.
 * - If the wheels are off straight with the stick centred, adjust
 *   MV_servoMid alone; min and max set the full-lock ends.
 */
