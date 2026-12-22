//********************************************************************************
//*** RC Vehicle Control System - Main Sketch ***
//*** Version: 3.0 - ESP-NOW gamepad controller (esp-now branch) ***
//*** For: JEEP, LANDY, SAKURA- CARS WITH BRUSHLESS MOTORS ***
//*** SELECT A VEHICLE IN Model_Variables.h ***
//********************************************************************************

#include <esp_now.h>
#include <WiFi.h>
#include "ESPNOW_Packets.h"
#include "esp_adc_cal.h"
#include "esp_task_wdt.h"
#include "esp_mac.h"          // esp_base_mac_addr_set() - blank MAC eFuse workaround
#include "Model_Variables.h"
#include "esp32-hal-ledc.h"

//********************************************************************************
//*** CONFIGURATION ***
//********************************************************************************

// No addresses to enter: the car announces its name over ESP-NOW once a second,
// and the controller lists the cars it hears on its Connect screen. The car is
// driven by the first controller that selects it and ignores all others until
// that controller has been silent for ESPNOW_LOCK_RELEASE_MS.
#define ESPNOW_FAILSAFE_MS     250   // Stop the car if no packet for this long
#define TELEMETRY_INTERVAL_MS  100   // Send battery/status to the controller at 10 Hz
#define BEACON_INTERVAL_MS     1000  // Announce this car (name, in use or free) this often
#define ESPNOW_LOCK_RELEASE_MS 3000  // Free the car for another controller after this long
                                     // without packets (0 = keep the first controller until power-off)

//********************************************************************************
//*** PIN DEFINITIONS ***
//********************************************************************************

// Steering Servo
int steerPin = 4;
int steerChannel = 1;
int steerMin = MV_servoMin;
int steerMid = MV_servoMid;
int steerMax = MV_servoMax;
bool steerInverted = MV_servoInverted;
int steerFreq = 50;
int steerTimerWidth = 16;

// Status LED - lights when emergencyStop() runs, clears on reconnect.
// GPIO 2 is the onboard blue LED on most ESP32 dev boards and is otherwise
// unused in this build.  A diagnostic you can read with no serial cable.
const int statusLedPin = 2;

// Motor ESC
int bldcPin = 25;
int bldcChannel = 2;
int bldcFreq = 50;
int bldcTimerWidth = 16;
int bldcRevMin = 3441;
int bldcFwdMax = 6554;
int bldcRevMinSlow = 4096;
int bldcFwdMaxSlow = 5898;
int bldcStopSpeed = 4915;
int bldcStartBoost = VEHICLE.motor.startBoost;  // From Model_Variables.h

// Winch Motors
uint8_t winchPWMChannel_1 = 4;
uint8_t winchPWMChannel_2 = 5;
int winchDirection_1 = 26;
int winchDirection_2 = 18;
uint32_t winchFreq = 30000;
uint8_t winchResolution = 8;

// Battery Monitor
const int batPin = 32;
int R1 = MV_R1;
int R2 = MV_R2;
float batCorrFactor = MV_batCorrFactor;

//********************************************************************************
//*** GLOBAL VARIABLES ***
//********************************************************************************

// Motor Control
float bldcTargetSpeed = 4915.0;
float bldcSmoothSpeed = 4915.0;
float ACCEL_SMOOTH_FACTOR = VEHICLE.motor.accelFactor;  // From Model_Variables.h
float DECEL_SMOOTH_FACTOR = VEHICLE.motor.decelFactor;  // From Model_Variables.h
int bldcCurrentSpeed = 4915;
int leftJoystickPos = 0;
unsigned long lastUpdateTime = 0;
const unsigned long UPDATE_INTERVAL = 20;

// Steering Control
int steerJoystickPos = 0;

// Battery Monitoring
#define BATTERY_SAMPLES 125 // TRY 125 - Number of samples for rolling average
float batteryReadings[BATTERY_SAMPLES];
int batteryIndex = 0;
bool batteryBufferFull = false;
unsigned long lastBatteryRead = 0;
const unsigned long BATTERY_READ_INTERVAL = 20;
unsigned long lastBatteryUpdate = 0;
const unsigned long BATTERY_UPDATE_INTERVAL = 1000;
float batteryVoltageCorr = 0;
float batteryVoltageAvg = 0;
float adcRead = 0;
float batteryVoltage = 0;
int rumbleCounter = 0;
float vOutMax = 8.4 * R2 / (R1 + R2);
float mSlope = 1 / (vOutMax / 8.4);

// Connection Status
bool linkWasConnected = false;
unsigned long lastConnectionCheck = 0;

// Controller input (filled by espnowService() in ESPNOW_Receiver.ino)
// Same ranges as the PS3 library used: sticks -128..127
struct ControllerInput {
  int  ly;           // Left stick Y:  UP = negative (forward), DOWN = positive
  int  rx;           // Right stick X: LEFT = negative, RIGHT = positive
  bool turbo;        // Left shoulder button (was PS3 L1)
  bool switchAUp;    // Switch A up   (winch unwind)
  bool switchADown;  // Switch A down (winch rewind)
  bool revClick;     // Throttle (left) stick click: one click arms reverse
};
ControllerInput ctrl = {0, 0, false, false, false, false};

// ESP-NOW receiver state
portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;
struct_message rxPacket = {128, 128, 128, 128, 0, 0, 0};
volatile unsigned long lastPacketTime = 0;
volatile bool packetReceived = false;
uint8_t lockedTxMac[6] = {0};
volatile bool txLocked = false;
bool txPeerAdded = false;
float smoothedRssi = -100;
bool rssiInitialized = false;
unsigned long lastTelemetryTime = 0;
unsigned long lastBeaconTime = 0;
const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// Status flags sent back to the controller (ACK_ defines in ESPNOW_Packets.h)
uint8_t carStatusFlags = 0;
bool batteryCriticalLatched = false;

// Last steering stick value written to the servo (9999 = force an update)
int steerLastRx = 9999;

// Connection Animation
enum ConnectionAnimState {
  CONN_IDLE,
  CONN_LEFT,
  CONN_CENTER_1,
  CONN_RIGHT,
  CONN_CENTER_2,
  CONN_DONE
};
ConnectionAnimState connState = CONN_IDLE;
unsigned long connAnimStartTime = 0;

//********************************************************************************
//*** SETUP ***
//********************************************************************************

void setup() {
  Serial.begin(115200);
  Serial.println("\n\n╔════════════════════════════════════════╗");
  Serial.println("║  RC Vehicle Control System v3.0        ║");
  Serial.println("║  ESP-NOW gamepad controller            ║");
  Serial.println("╚════════════════════════════════════════╝");
  Serial.printf("\nVehicle: %s\n", VEHICLE.name);
  Serial.printf("Motor Tuning - Accel: %.2f, Decel: %.2f, Boost: %d\n\n", 
                ACCEL_SMOOTH_FACTOR, DECEL_SMOOTH_FACTOR, bldcStartBoost);
  
  // Initialize Watchdog Timer (ESP32 Arduino Core 3.x)
  Serial.println("Initializing watchdog timer...");
  esp_task_wdt_config_t wdt_config = {
    .timeout_ms = 3000,
    .idle_core_mask = 0,
    .trigger_panic = true
  };
  esp_task_wdt_init(&wdt_config);
  esp_task_wdt_add(NULL);
  
  // Initialize ESP-NOW receiver
  Serial.println("Initializing ESP-NOW...");
  if (!espnowInit()) {
    Serial.println("⚠️  ESP-NOW init FAILED - restart the car");
    while(1) { 
      delay(1000); 
      esp_task_wdt_reset();
    }
  }
  Serial.println("ESP-NOW OK");
  
  // Status LED
  pinMode(statusLedPin, OUTPUT);
  digitalWrite(statusLedPin, LOW);

  // Battery Setup
  Serial.println("Configuring battery monitor...");
  pinMode(batPin, INPUT);
  analogSetPinAttenuation(batPin, ADC_11db);
  
  // Winch PWM Setup (ESP32 Arduino Core 3.x)
  Serial.println("Configuring winch...");
  pinMode(winchDirection_1, OUTPUT);
  pinMode(winchDirection_2, OUTPUT);
  digitalWrite(winchDirection_1, LOW);
  digitalWrite(winchDirection_2, LOW);
  delay(100);
  ledcAttach(winchDirection_1, winchFreq, winchResolution);
  ledcAttach(winchDirection_2, winchFreq, winchResolution);

  delay(100);

  // Steering Servo Setup
  Serial.println("Configuring steering...");
  ledcAttach(steerPin, steerFreq, steerTimerWidth);

  delay(100);

  // ESC Motor Setup
  Serial.println("Configuring motor ESC...");
  ledcAttach(bldcPin, bldcFreq, bldcTimerWidth);
  ledcWrite(bldcPin, bldcStopSpeed);

  delay(500);

  // Center steering after power stabilizes
  Serial.println("Centering steering...");
  ledcWrite(steerPin, steerMid);
  
  Serial.println("\n✓ Initialization complete");
  Serial.println("Waiting for controller...");
  Serial.println("Turn on the controller and select this car\n");
}

//********************************************************************************
//*** MAIN LOOP ***
//********************************************************************************

void loop() {
  esp_task_wdt_reset();

  // Copy the latest controller packet and send telemetry back
  espnowService();

  // Battery is sampled all the time so the controller always sees the voltage
  computeBatteryVoltage();
  
  // Check connection status every 20ms
  if (millis() - lastConnectionCheck > 20) {
    lastConnectionCheck = millis();
    
    bool currentlyConnected = espnowIsConnected();
    
    // Detect new connection
    if (currentlyConnected && !linkWasConnected) {
      linkWasConnected = true;
      digitalWrite(statusLedPin, LOW);   // clear the emergency-stop indicator
      Serial.println("\n✓✓✓ Controller is CONNECTED and ACTIVE! ✓✓✓\n");
      if (!batteryCriticalLatched) {
        onConnection();   // Steering wiggle welcome animation
      }
    }
    
    // Detect disconnection (no packet for ESPNOW_FAILSAFE_MS)
    if (!currentlyConnected && linkWasConnected) {
      linkWasConnected = false;
      Serial.println("\n⚠️  Controller signal LOST\n");
      emergencyStop();
      Serial.println("Waiting for controller...\n");
    }
  }
  
  // Critical battery: stop once and stay stopped until the battery is replaced.
  // (Non-blocking: the old delay(5000) here tripped the 3 s watchdog and rebooted the car.)
  if (!batteryCriticalLatched && batteryVoltageCorr > 0 && batteryVoltageCorr < 6.5) {
    batteryCriticalLatched = true;
    carStatusFlags |= ACK_CAR_BATT_CRIT;
    Serial.printf("🔋 CRITICAL BATTERY: %.2fV - STOPPED until battery is replaced\n", batteryVoltageCorr);
    emergencyStop();
  }
  if (batteryCriticalLatched) {
    // Keep commanding neutral and keep BLDC_move() running, so the motor ramps
    // down and stays there.  A one-shot write to the ESC is not enough: this ESC
    // ignores a single-frame step and holds its last throttle.
    ctrl.ly = 0;
    ctrl.rx = 0;
    ctrl.turbo = false;
    BLDC_move();
    delay(10);
    return;
  }

  // Main operation when connected
  if (linkWasConnected) {
    handleSteering();
    BLDC_move();
    handleWinch();              // switch A: up = unwind, down = rewind, centre = stop; soft start
    updateConnectionAnimation();
  } else {
    // Not connected.  espnowService() has already forced ctrl.ly to zero, so
    // BLDC_move() ramps the ESC down to neutral exactly as it does when the
    // stick is centred - the sequence this ESC actually obeys - and then holds
    // it there.  This is the failsafe; emergencyStop() only handles steering,
    // the winch and the indicator.
    BLDC_move();
    delay(10);
  }
}
