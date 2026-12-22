//********************************************************************************
//*** Battery Monitoring Component ***
//*** Non-blocking battery voltage monitoring, warnings sent to the controller ***
//********************************************************************************

void computeBatteryVoltage() {
  
  unsigned long currentMillis = millis();
  
  // Sample battery voltage at fixed interval (50Hz)
  if (currentMillis - lastBatteryRead >= BATTERY_READ_INTERVAL) {
    lastBatteryRead = currentMillis;
    sampleBattery();
  }
  
  // Update battery status display at slower interval (1Hz)
  if (batteryBufferFull && (currentMillis - lastBatteryUpdate >= BATTERY_UPDATE_INTERVAL)) {
    lastBatteryUpdate = currentMillis;
    updateBatteryStatus();
  }
}

//------------------------------------------------------------------------------
// Sample Battery Voltage
//------------------------------------------------------------------------------
void sampleBattery() {
  
  // Read ADC value
  adcRead = analogRead(batPin);
  
  // Calibrate using ESP32's built-in calibration
  batteryVoltage = readADC_Cal(adcRead) * 0.001;  // Convert mV to V
  
  // Apply correction factor (if needed)
  batteryVoltage -= batCorrFactor;
  
  // Store in circular buffer for rolling average
  batteryReadings[batteryIndex] = batteryVoltage;
  batteryIndex++;
  
  // Wrap around when buffer is full
  if (batteryIndex >= BATTERY_SAMPLES) {
    batteryIndex = 0;
    batteryBufferFull = true;
  }
}

//------------------------------------------------------------------------------
// Update Battery Status
//------------------------------------------------------------------------------
void updateBatteryStatus() {
  
  // Calculate rolling average of last N samples
  float sum = 0;
  for (int i = 0; i < BATTERY_SAMPLES; i++) {
    sum += batteryReadings[i];
  }
  batteryVoltageAvg = sum / BATTERY_SAMPLES;
  
  // Apply voltage divider correction to get actual battery voltage
  batteryVoltageCorr = batteryVoltageAvg * mSlope;
  
  // Update the low-battery warning sent to the controller
  updateBatteryWarning(batteryVoltageCorr);
  
  // Print status to serial monitor (when voltage changes or every 5 seconds)
  static float lastPrintedVoltage = 0;
  static unsigned long lastPrint = 0;
  
  if (abs(batteryVoltageCorr - lastPrintedVoltage) > 0.1 || (millis() - lastPrint > 5000)) {
    printBatteryStatus(batteryVoltageCorr);
    lastPrintedVoltage = batteryVoltageCorr;
    lastPrint = millis();
  }
}

//------------------------------------------------------------------------------
// Update Low-Battery Warning (replaces the PS3 LEDs and rumble)
//------------------------------------------------------------------------------
// The controller shows the voltage on its screen and beeps when
// ACK_CAR_BATT_LOW is set. Critical (< 6.5 V) is handled in the main loop.
void updateBatteryWarning(float voltage) {
  
  const int WARNING_DELAY_SECONDS = 15;   // Ignore short voltage sags under load
  
  if (voltage > 6.7) {
    // Full, good or low-but-OK: no warning
    rumbleCounter = 0;
    carStatusFlags &= ~ACK_CAR_BATT_LOW;
  } 
  else if (rumbleCounter >= WARNING_DELAY_SECONDS) {
    // Very low for 15 s in a row - warn the driver
    carStatusFlags |= ACK_CAR_BATT_LOW;
  } 
  else {
    // Count up to the delay (this runs once a second)
    rumbleCounter++;
  }
}

//------------------------------------------------------------------------------
// Print Battery Status to Serial Monitor
//------------------------------------------------------------------------------
void printBatteryStatus(float voltage) {
  
  Serial.print("🔋 Battery: ");
  Serial.print(voltage, 2);
  Serial.print("V ");
  
  // Visual battery indicator
  if (voltage > 8.0) {
    Serial.println("████ (Full)");
  } else if (voltage > 7.3) {
    Serial.println("███░ (Good)");
  } else if (voltage > 6.7) {
    Serial.println("██░░ (Low)");
  } else if (voltage > 6.5) {
    Serial.println("█░░░ ⚠️  (Very Low - Charge Soon!)");
  } else {
    Serial.println("░░░░ ⛔ (CRITICAL - System will stop!)");
  }
}

//------------------------------------------------------------------------------
// ADC Calibration Function
//------------------------------------------------------------------------------
uint32_t readADC_Cal(int ADC_Raw) {
  
  esp_adc_cal_characteristics_t adc_chars;
  
  // Use ESP32's built-in calibration data
  esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_11, ADC_WIDTH_BIT_12, 1100, &adc_chars);
  
  // Convert raw ADC value to calibrated voltage in mV
  return esp_adc_cal_raw_to_voltage(ADC_Raw, &adc_chars);
}

//********************************************************************************
//*** Battery Monitoring Notes ***
//********************************************************************************
/*
 * Battery Voltage Monitoring (2S LiPo)
 *
 * Hardware
 * - Divider from the pack to GPIO 32 (ADC1, 11 dB attenuation).  R1 (high
 *   side) and R2 (low side) are per vehicle: MV_R1 / MV_R2 in
 *   Model_Variables.h, about 100k / 41.6k, so 8.4 V reads about 2.5 V at the pin.
 *   A 0.1 uF capacitor across R2 helps with noise.
 * - mSlope (main sketch) scales the pin voltage back up to the pack voltage
 *   from R1 and R2.
 *
 * Sampling
 * - One reading every 20 ms (BATTERY_READ_INTERVAL), calibrated through the
 *   ESP32's eFuse ADC calibration (readADC_Cal).
 * - Rolling average of BATTERY_SAMPLES (125) readings, about 2.5 s, so motor
 *   load sags are smoothed out.
 * - The averaged voltage is updated and checked once a second
 *   (BATTERY_UPDATE_INTERVAL) and printed when it moves 0.1 V or every 5 s.
 *
 * Thresholds
 * - Above 6.7 V: no warning (serial shows Full > 8.0, Good > 7.3, Low > 6.7).
 * - Below 6.7 V for 15 s in a row: ACK_CAR_BATT_LOW is set in the telemetry.
 *   The controller beeps and shows the warning.  The 15 s delay ignores
 *   short sags under load.  (The counter is still called rumbleCounter from
 *   the PS3 days; it counts seconds below 6.7 V.)
 * - Below 6.5 V (3.25 V per cell): critical.  The main loop latches it, sets
 *   ACK_CAR_BATT_CRIT, calls emergencyStop() and keeps the car stopped until
 *   the pack is changed (power cycle).  It will not even do its welcome wiggle.
 *
 * Calibration
 * - Measure the pack with a multimeter and compare with the serial monitor or
 *   the controller's display.
 * - MV_batCorrFactor (Model_Variables.h) is subtracted from the PIN voltage
 *   before scaling, so its effect on the pack reading is about 3.4 x larger.
 *   Positive lowers the reading, negative raises it.  Small steps: 0.01-0.05.
 * - Known issue: the reading shifts with USB connected, enough for the
 *   controller to report a low battery.  Calibrate with USB unplugged.
 */
