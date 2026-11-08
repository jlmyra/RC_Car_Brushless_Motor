//********************************************************************************
//*** Winch Control Component ***
//*** Handles winch motor control via controller switch A ***
//*** Not called from loop() at the moment - add handleWinch() there for the winch car ***
//********************************************************************************

// Fixed winch speed (0-255). The PS3 D-pad was pressure sensitive; the
// controller's switch is on/off, so 204 = the old 80 % maximum.
const int WINCH_SPEED = 204;

void handleWinch() {
  
  static int lastState = 0;   // 0 = stopped, 1 = unwind, -1 = rewind
  int state = 0;
  if (ctrl.switchAUp)   state = 1;    // Switch A up   = unwind
  if (ctrl.switchADown) state = -1;   // Switch A down = rewind
  
  if (state == lastState) return;     // Only act on changes
  lastState = state;
  
  if (state == 1) {
    // Unwind (channel 1 off, channel 2 active)
    ledcWrite(winchDirection_1, 0);
    ledcWrite(winchDirection_2, WINCH_SPEED);
    Serial.println("Winch UNWIND");
  } else if (state == -1) {
    // Rewind (channel 2 off, channel 1 active)
    ledcWrite(winchDirection_2, 0);
    ledcWrite(winchDirection_1, WINCH_SPEED);
    Serial.println("Winch REWIND");
  } else {
    // Switch centred - stop winch
    ledcWrite(winchDirection_1, 0);
    ledcWrite(winchDirection_2, 0);
  }
}

//********************************************************************************
//*** Winch Control Notes ***
//********************************************************************************
/*
 * Winch Motor Control:
 * 
 * Hardware Setup:
 * - Winch motor connected via H-bridge or dual motor driver
 * - GPIO 26 (winchPWMChannel_1) - Forward direction control
 * - GPIO 18 (winchPWMChannel_2) - Reverse direction control
 * 
 * Control Method:
 * - D-pad UP = Unwind winch (let out cable)
 * - D-pad DOWN = Rewind winch (pull in cable)
 * - Analog pressure sensitive (0-255)
 * - Speed limited to 80% for better control
 * 
 * Safety Features:
 * - Opposite channel forced LOW before activating direction
 * - Prevents shoot-through (both channels active simultaneously)
 * - Motor stops immediately when button released
 * - Emergency stop also disables winch
 * 
 * Speed Control:
 * - Button pressure is analog (0-255)
 * - Light press = slow winch speed
 * - Full press = 80% of maximum speed
 * - Multiply factor can be adjusted:
 *   - 0.5 = Very slow, very controlled
 *   - 0.8 = Default, good control
 *   - 1.0 = Full speed, less control
 * 
 * Wiring:
 * - ESP32 GPIO 26 → Motor Driver IN1 (PWM)
 * - ESP32 GPIO 18 → Motor Driver IN2 (PWM)
 * - Motor Driver → Winch Motor
 * - Separate power supply for motor driver (not from ESP32!)
 * - Common ground between ESP32 and motor driver
 * 
 * Modifications:
 * - To swap direction: Swap channel 1 and channel 2 in code
 * - To change speed: Adjust multiplication factor (0.8)
 * - To add ramping: Apply exponential smoothing like motor control
 * - To limit torque: Reduce PWM frequency or duty cycle
 * 
 * PWM Settings:
 * - Frequency: 30kHz (high frequency for smooth motor operation)
 * - Resolution: 8-bit (0-255 levels)
 * - Higher frequency = smoother operation, less motor whine
 * - Lower frequency = more torque at low speeds
 */
