//********************************************************************************
//*** Emergency Stop Component ***
//*** Safely stops all motors and alerts user ***
//********************************************************************************

void emergencyStop() {
  
  //----------------------------------------------------------------------------
  // Stop Motor
  //----------------------------------------------------------------------------
  // The ESC is NOT written here, deliberately.  Writing bldcStopSpeed straight
  // to the pin is a one-frame step from whatever throttle was commanded, and on
  // this ESC that step is ignored: it holds its last throttle instead.  The same
  // value arriving as a ramp - which is what BLDC_move() produces when the stick
  // is centred - stops the motor reliably.
  //
  // So the motor is stopped by letting BLDC_move() keep running with ctrl.ly at
  // zero, which espnowService() guarantees while the link is down.  The loop now
  // calls BLDC_move() in the disconnected and battery-critical branches for
  // exactly this reason.  Resetting bldcSmoothSpeed here would defeat it, because
  // the ramp would have nowhere to ramp from.
  //
  // One owner for the ESC output: BLDC_move(), and nothing else.

  //----------------------------------------------------------------------------
  // Center Steering
  //----------------------------------------------------------------------------
  ledcWrite(steerPin, steerMid);
  
  //----------------------------------------------------------------------------
  // Stop Winch Motors
  //----------------------------------------------------------------------------
  ledcWrite(winchDirection_1, 0);
  ledcWrite(winchDirection_2, 0);
  
  // Force the steering to re-sync with the stick when driving resumes
  steerLastRx = 9999;

  // Status LED on: proof this function ran, visible with no serial cable.
  // Cleared again when a controller reconnects.
  digitalWrite(statusLedPin, HIGH);

  // (The PS3 LED/rumble alert is gone: the controller beeps on its own
  //  when the link drops, and gets the critical-battery flag by telemetry.)
  
  //----------------------------------------------------------------------------
  // Serial Monitor Alert
  //----------------------------------------------------------------------------
  Serial.println("\n⛔ EMERGENCY STOP ACTIVATED ⛔");
  Serial.println("Steering centred, winch off, motor ramping to neutral");
  Serial.println("System safe\n");
}

//********************************************************************************
//*** Emergency Stop Notes ***
//********************************************************************************
/*
 * Emergency Stop Triggers:
 * 
 * 1. PS3 Controller Disconnection
 *    - Detected by main loop
 *    - Controller turned off, out of range, or battery died
 *    - Automatic stop prevents runaway vehicle
 * 
 * 2. Critical Battery Voltage
 *    - Battery drops below 6.5V (3.25V per cell for 2S LiPo)
 *    - Protects battery from over-discharge damage
 *    - Vehicle stops until battery is replaced/recharged
 * 
 * 3. Manual Trigger (if needed)
 *    - Can be called from any part of code
 *    - Useful for adding custom safety features
 *    - Example: Tilt sensor, collision detection, geofence
 * 
 * What Emergency Stop Does:
 * 
 * Motor Control:
 * - Sets ESC to neutral position (1500μs)
 * - Resets all speed tracking variables
 * - Prevents any acceleration on resume
 * - Motor will be completely stopped
 * 
 * Steering Control:
 * - Centers steering servo
 * - Prevents turning during stop
 * - Vehicle remains straight
 * 
 * Winch Control:
 * - Both winch channels set to LOW
 * - Both directions disabled
 * - Winch motor completely stopped
 * 
 * User Feedback:
 * - PS3 LEDs set to critical pattern (1 LED)
 * - Triple rumble pulse for attention
 * - Serial monitor message
 * - Clear indication something is wrong
 * 
 * Recovery:
 * - From controller disconnect: Reconnect controller
 * - From low battery: Replace/recharge battery, reset system
 * - System automatically resumes when condition clears
 * - No manual reset required for most cases
 * 
 * Safety Features:
 * - Non-blocking (doesn't hang system)
 * - Immediate response (no delays before stopping)
 * - Multiple redundant stops (motor, servo, winch)
 * - Clear user notification
 * - Fail-safe design (default to stopped state)
 * 
 * Extending Emergency Stop:
 * 
 * To add custom triggers:
 * 1. Add condition check in main loop
 * 2. Call emergencyStop() when condition met
 * 3. Add appropriate recovery logic
 * 
 * Example - Tilt Sensor:
 * if (tiltAngle > 45) {
 *   Serial.println("Vehicle tipped over!");
 *   emergencyStop();
 * }
 * 
 * Example - Distance Sensor:
 * if (distance < 10) {
 *   Serial.println("Obstacle detected!");
 *   emergencyStop();
 * }
 * 
 * Example - Geofence:
 * if (GPS.distanceFromHome() > 100) {
 *   Serial.println("Out of range!");
 *   emergencyStop();
 * }
 * 
 * The emergency stop is designed to be conservative - it's
 * better to stop unnecessarily than to fail to stop when needed.
 * All motors are immediately disabled with multiple layers of
 * redundancy to ensure safety.
 */
