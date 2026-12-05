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

    // Invert direction if servo is mounted backwards
    if (steerInverted) {
      x_position = -x_position;
    }

    // Map joystick range (-128 to +128) to servo PWM range
    // Left stick (-128) → steerMin
    // Center (0) → centered position
    // Right stick (+128) → steerMax
    steerJoystickPos = map(x_position, -128, 128, steerMin, steerMax);
    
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
 * Steering Calibration:
 * 
 * The steering servo needs calibration so that:
 * - Joystick centered (0) = Wheels straight ahead
 * - Joystick full left (-128) = Maximum left turn
 * - Joystick full right (+128) = Maximum right turn
 * 
 * How to Calibrate:
 * 
 * 1. Power on vehicle
 * 2. Center the joystick
 * 3. Check if wheels point straight ahead
 * 4. If NOT straight:
 *    a. Move joystick full left - note wheel position
 *    b. Move joystick full right - note wheel position
 *    c. Adjust steerMin and steerMax in Model_Variables.h
 * 
 * Typical PWM Values (16-bit, 50Hz):
 * - 1000μs = 3277 ticks
 * - 1500μs = 4915 ticks (usually center)
 * - 2000μs = 6554 ticks
 * 
 * Example Adjustments:
 * 
 * If wheels turn left when centered:
 * - Increase steerMin slightly
 * - Or decrease steerMax slightly
 * 
 * If wheels turn right when centered:
 * - Decrease steerMin slightly
 * - Or increase steerMax slightly
 *
 * If steering is inverted (left goes right):
 * - Set .inverted = true in the vehicle's steering configuration
 * - This negates the joystick input before mapping to PWM
 * - Much cleaner than swapping min/max values
 *
 * Current Settings (from Model_Variables.h):
 * - steerMin = Vehicle-specific (left turn)
 * - steerMid = 4915 (center)
 * - steerMax = Vehicle-specific (right turn)
 * - steerInverted = Vehicle-specific (true for backwards-mounted servos)
 *
 * The dead zone of 2 prevents jitter from small joystick movements
 * when the stick is near center. Increase this value if you experience
 * twitchy steering when the joystick is barely touched.
 */
