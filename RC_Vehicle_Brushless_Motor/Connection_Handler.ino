//********************************************************************************
//*** Connection Handler Component ***
//*** Controller connection welcome animation (called from the main loop) ***
//********************************************************************************

//------------------------------------------------------------------------------
// Connection Event Handler
//------------------------------------------------------------------------------
void onConnection() {
  
  // Called by the main loop when controller packets start arriving
  Serial.println("\n╔════════════════════════════════════╗");
  Serial.println("║  CONTROLLER CONNECTED!             ║");
  Serial.println("╚════════════════════════════════════╝\n");
  
  // Start connection welcome animation
  connState = CONN_LEFT;
  connAnimStartTime = millis();
}

//------------------------------------------------------------------------------
// Connection Animation (Steering Wiggle)
//------------------------------------------------------------------------------
void updateConnectionAnimation() {
  
  // Skip if animation is not active
  if (connState == CONN_IDLE || connState == CONN_DONE) return;
  
  unsigned long elapsed = millis() - connAnimStartTime;
  
  switch(connState) {
    
    //--------------------------------------------------------------------------
    case CONN_LEFT:
      // Turn steering full left (written every pass: an 'elapsed == 0' test missed
      // whenever the loop did not land on that exact millisecond)
      ledcWrite(steerPin, steerMax);
      // Wait 500ms, then move to next state
      if (elapsed > 500) {
        connState = CONN_CENTER_1;
        connAnimStartTime = millis();
      }
      break;

    //--------------------------------------------------------------------------
    case CONN_CENTER_1:
      // Return to center (written every pass: an 'elapsed == 0' test missed
      // whenever the loop did not land on that exact millisecond)
      ledcWrite(steerPin, steerMid);
      // Wait 500ms, then move to next state
      if (elapsed > 500) {
        connState = CONN_RIGHT;
        connAnimStartTime = millis();
      }
      break;

    //--------------------------------------------------------------------------
    case CONN_RIGHT:
      // Turn steering full right (written every pass: an 'elapsed == 0' test missed
      // whenever the loop did not land on that exact millisecond)
      ledcWrite(steerPin, steerMin);
      // Wait 500ms, then move to next state
      if (elapsed > 500) {
        connState = CONN_CENTER_2;
        connAnimStartTime = millis();
      }
      break;

    //--------------------------------------------------------------------------
    case CONN_CENTER_2:
      // Return to center and finish (written every pass: an 'elapsed == 0' test missed
      // whenever the loop did not land on that exact millisecond)
      ledcWrite(steerPin, steerMid);
      // Wait 500ms, then complete animation
      if (elapsed > 500) {
        connState = CONN_DONE;
        steerLastRx = 9999;   // Let the stick take over the steering again
        Serial.println("✓ Connection animation complete - Ready to drive!\n");
      }
      break;
    
    //--------------------------------------------------------------------------
    default:
      break;
  }
}

//********************************************************************************
//*** Connection Handler Notes ***
//********************************************************************************
/*
 * Connection (ESP-NOW gamepad controller)
 *
 * How a controller finds the car
 * 1. The car broadcasts its name (VEHICLE.name) once a second and whether it
 *    is in use.  No pairing and no MAC address to enter.
 * 2. The controller's Connect screen lists the cars it hears; select one
 *    with OK.
 * 3. The car locks onto the first controller that drives it and ignores all
 *    others until that controller has been silent for ESPNOW_LOCK_RELEASE_MS
 *    (3 s).  See ESPNOW_Receiver.ino.
 *
 * Connect
 * - The main loop sees packets arrive (linkWasConnected goes true), clears the
 *   status LED (GPIO 2) and calls onConnection(), unless the battery is
 *   critical.
 * - onConnection() starts the welcome wiggle: full left, centre, full right,
 *   centre, 500 ms each, 2 s in all.  Non-blocking: updateConnectionAnimation()
 *   is called every loop pass and steps through the states below.  At the end
 *   it sets steerLastRx = 9999 so the stick takes the steering back.
 *
 * Disconnect
 * - No packet for ESPNOW_FAILSAFE_MS (250 ms): the main loop calls
 *   emergencyStop() - motor ramps to neutral, steering centres, winch off,
 *   status LED on.  The controller beeps on its own.
 *
 * Animation states
 * - CONN_IDLE      no animation
 * - CONN_LEFT      steering full left
 * - CONN_CENTER_1  centre
 * - CONN_RIGHT     steering full right
 * - CONN_CENTER_2  centre, then done
 * - CONN_DONE      finished
 *
 * Troubleshooting
 * - Car not on the Connect screen: check the serial monitor (115200) shows
 *   "Car MAC address" at boot.  Some MiniKits have a blank MAC eFuse; the car
 *   sets its own address (MV_MAC) for that reason.
 * - Car shown "in use": another controller has it; wait 3 s after that
 *   controller stops.
 * - Connects but no wiggle: check the servo power and steerMin / steerMax.
 */
