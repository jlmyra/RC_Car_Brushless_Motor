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
  // winchStop() also clears the soft-start ramp and holds the winch off until
  // switch A has been back to centre.
  winchStop();
  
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
 * Emergency Stop
 *
 * Triggers (both in the main loop)
 * 1. Signal lost: no controller packet for ESPNOW_FAILSAFE_MS (250 ms) -
 *    controller off, out of range, or its battery flat.
 * 2. Critical battery: below 6.5 V (3.25 V per cell).  Latched: the car stays
 *    stopped until the pack is changed.
 * Anything else can call emergencyStop() too (tip-over, obstacle, ...), as
 * long as it follows the ESC rule below.
 *
 * What it does
 * - Motor: nothing written here.  The ESC ignores a one-frame step to neutral
 *   and holds its last throttle, so the stop comes from BLDC_move() ramping to
 *   neutral with ctrl.ly at zero, which the loop keeps doing while
 *   disconnected or battery-critical.  BLDC_move() is the only writer of the
 *   ESC pin.  Do not add an ESC write here.
 * - Steering: centred (steerMid), and steerLastRx = 9999 so the stick takes
 *   over cleanly when driving resumes.
 * - Winch: winchStop() - both pins off, soft-start ramp cleared, and the winch
 *   stays off until switch A has been back to centre.
 * - Status LED (GPIO 2) on, readable with no serial cable.  Cleared when a
 *   controller reconnects.
 * - Serial monitor message.
 *
 * Feedback to the driver
 * - The controller beeps by itself when the link drops.
 * - Low and critical battery reach the controller as telemetry flags
 *   (ACK_CAR_BATT_LOW / ACK_CAR_BATT_CRIT) for its screen and buzzer.
 *
 * Recovery
 * - Signal lost: reconnect.  The LED clears, the car does its welcome wiggle,
 *   and driving resumes.  The winch needs switch A back to centre first.
 * - Critical battery: change the pack (power cycle).
 */
