#ifndef MODEL_VARIABLES_H
#define MODEL_VARIABLES_H

// Two identical copies, side by side in RC_Car_Brushless_Motor:
//   RC_Vehicle_Brushless_Motor/Model_Variables.h               (the car)
//   RC_Brushless_Motor_Steering_Calibration/Model_Variables.h  (calibration tool)
// Arduino will only include from a sketch's own folder, hence two copies.
// After calibrating: tools/sync_model_variables.sh cal   (copies it to the car)
// A pre-commit check refuses a commit while the two differ.

//********************************************************************************
// VEHICLE CONFIGURATION SYSTEM
// Each vehicle can have different calibration and tuning
//********************************************************************************

// ┌─────────────────────────────────────────────────────────────────┐
// │  SELECT YOUR VEHICLE: Uncomment ONE vehicle below               │
// └─────────────────────────────────────────────────────────────────┘

//#define VEHICLE_SAKURA
#define VEHICLE_JEEP
//#define VEHICLE_LANDY


//********************************************************************************
// VEHICLE CONFIGURATION STRUCTURES
//********************************************************************************

struct ServoCalibration {
  int min;           // Minimum PWM value (full left turn)
  int mid;           // Center PWM value (wheels straight)
  int max;           // Maximum PWM value (full right turn)
  bool inverted;     // True if servo is mounted backwards
};

struct MotorTuning {
  float accelFactor;      // Acceleration smoothness (0.05 = slow, 0.30 = fast)
  float decelFactor;      // Deceleration smoothness (0.05 = slow, 0.20 = fast)
  int startBoost;         // Extra power at low speeds (0-100)
};

struct VoltageDivider {
  int R1;                      // Voltage divider resistor 1 (Ohms)
  int R2;                      // Voltage divider resistor 2 (Ohms)
  float correctionFactor;      // Voltage correction offset
};

//********************************************************************************
// MAC ADDRESSES
//
// Several of these MH-ET LIVE MiniKits shipped with a blank MAC eFuse and report
// 00:00:00:00:00:00.  ESP-NOW needs a valid unicast address to register peers,
// and an all-zero one resets the car the moment a controller connects.
// espnowInit() calls esp_base_mac_addr_set(MV_MAC) before Wi-Fi starts.
//
// Rules if you change these: first byte 0x02 means locally administered and
// unicast - the low bit MUST stay 0.  Give every vehicle a different last byte.
// The address belongs to the vehicle, not the board, so swapping an ESP32
// between cars keeps each car's identity on the controller's Connect screen.
//
// Deliberately a macro only, with no copy in VehicleConfig below: the servo
// endpoints already show what happens when the same value lives in two places.
//********************************************************************************

struct VehicleConfig {
  const char* name;            // Vehicle name for display
  ServoCalibration steering;   // Steering servo calibration
  MotorTuning motor;           // Motor acceleration tuning
  VoltageDivider battery;      // Battery monitoring config
};

//********************************************************************************
// VEHICLE DEFINITIONS
//********************************************************************************

#ifdef VEHICLE_SAKURA
  const VehicleConfig VEHICLE = {
    .name = "Sakura",
     .steering = {
    .min = 4096,      // 1250 us
    .mid = 4951,      // 1511 us (straight ahead)
    .max = 5734,      // 1750 us
    .inverted = true
  },
    .motor = {
      .accelFactor = 0.15,      // Moderate acceleration
      .decelFactor = 0.15,      // Smooth deceleration
      .startBoost = 33          // Small boost to get moving
    },
    .battery = {
      .R1 = 99500,
      .R2 = 41600,
      .correctionFactor = 0.0
    }
  };

  // Legacy defines for compatibility
#define MV_servoMin 4096
  #define MV_servoMid 4951
  #define MV_servoMax 5734
  #define MV_servoInverted true
  #define MV_R1 99500
  #define MV_R2 41600
  #define MV_batCorrFactor 0.0
  #define MV_MAC {0x02, 0x4A, 0xEE, 0x00, 0x00, 0x01}
#endif

#ifdef VEHICLE_JEEP
  const VehicleConfig VEHICLE = {
    .name = "Jeep",
    .steering = {
      // Endpoints brought in from 3800/6800: 6600 stalled the servo against its
      // mechanical stop during the connection wiggle, and the stall current
      // browned out the ESP32 into a reboot loop.  These are deliberately
      // conservative - widen each end 100 at a time until the servo just starts
      // to strain, then back off 100.  Keep these in step with the MV_ macros
      // below, which are what the running code actually reads.
     .min = 3932,      // 1200 us
    .mid = 5243,      // 1600 us (straight ahead)
    .max = 6472,      // 1975 us
    .inverted = false
  },
    .motor = {
      .accelFactor = 0.20,      // Faster acceleration (heavier vehicle)
      .decelFactor = 0.15,      // Faster stopping
      .startBoost = 50          // More boost for heavy vehicle
    },
    .battery = {
      .R1 = 101600,
      .R2 = 41600,
      .correctionFactor = 0.0
    }
  };

  // Legacy defines for compatibility.  THESE are the values the code reads.
    #define MV_servoMin 3932
  #define MV_servoMid 5243
  #define MV_servoMax 6472
  #define MV_servoInverted false
  #define MV_R1 101600
  #define MV_R2 41600
  #define MV_batCorrFactor 0.0
  #define MV_MAC {0x02, 0x4A, 0xEE, 0x00, 0x00, 0x02}
#endif

#ifdef VEHICLE_LANDY
  const VehicleConfig VEHICLE = {
    .name = "Landy",
     .steering = {
    .min = 3785,      // 1155 us
    .mid = 4951,      // 1511 us (straight ahead)
    .max = 5816,      // 1775 us
    .inverted = false
  },
    .motor = {
      .accelFactor = 0.18,      // Medium-fast acceleration
      .decelFactor = 0.15,      // Medium deceleration
      .startBoost = 40          // Medium boost
    },
    .battery = {
      .R1 = 102800,
      .R2 = 41700,
      .correctionFactor = 0.0
    }
  };

  // Legacy defines for compatibility
  #define MV_servoMin 3785
  #define MV_servoMid 4951
  #define MV_servoMax 5816
  #define MV_servoInverted false
  #define MV_R1 102800
  #define MV_R2 41700
  #define MV_batCorrFactor 0.0
  #define MV_MAC {0x02, 0x4A, 0xEE, 0x00, 0x00, 0x03}
#endif


//********************************************************************************
// VALIDATION
//********************************************************************************

#if !defined(VEHICLE_SAKURA) && !defined(VEHICLE_LANDY) && !defined(VEHICLE_JEEP)
  #error "No vehicle selected! Uncomment one vehicle definition in Model_Variables.h"
#endif

//********************************************************************************
// TUNING GUIDE
//********************************************************************************
/*
 * MOTOR TUNING PARAMETERS:
 * 
 * accelFactor (Acceleration Smoothness):
 * - Range: 0.05 to 0.30
 * - Lower = Smoother, slower acceleration
 * - Higher = More aggressive, faster acceleration
 * - Recommended starting points:
 *   - Light vehicles: 0.20 - 0.25
 *   - Medium vehicles: 0.15 - 0.20
 *   - Heavy vehicles: 0.15 - 0.18
 * 
 * decelFactor (Deceleration/Braking Smoothness):
 * - Range: 0.05 to 0.20
 * - Lower = Smoother, coasting deceleration
 * - Higher = More aggressive braking
 * - Recommended starting points:
 *   - Sporty/racing: 0.15 - 0.20 (quick stops)
 *   - Crawler/scale: 0.08 - 0.12 (smooth)
 *   - General use: 0.10 - 0.15
 * 
 * startBoost (Low-Speed Power Boost):
 * - Range: 0 to 100
 * - Helps overcome initial motor friction
 * - Higher values for:
 *   - Heavy vehicles
 *   - High gear ratios
 *   - Sticky surfaces
 * - Lower values for:
 *   - Light vehicles
 *   - Low gear ratios (fast)
 *   - Smooth surfaces
 * - Recommended starting points:
 *   - Light/fast: 20 - 30
 *   - Medium: 30 - 40
 *   - Heavy/crawler: 40 - 60
 * 
 * TUNING PROCESS:
 * 
 * 1. Start with conservative values (accel=0.15, decel=0.10, boost=33)
 * 2. Test acceleration:
 *    - Too slow/sluggish? Increase accelFactor by 0.03
 *    - Too jerky/wheelspin? Decrease accelFactor by 0.03
 * 3. Test deceleration:
 *    - Too abrupt? Decrease decelFactor by 0.02
 *    - Takes too long to stop? Increase decelFactor by 0.02
 * 4. Test low-speed movement:
 *    - Doesn't start smoothly? Increase startBoost by 5-10
 *    - Jerks forward? Decrease startBoost by 5-10
 * 5. Fine-tune in small increments (0.01-0.02) until perfect
 * 
 * EXAMPLES BY VEHICLE TYPE:
 * 
 * Racing Buggy (light, fast):
 *   accelFactor = 0.25 (aggressive)
 *   decelFactor = 0.15 (quick stops)
 *   startBoost = 25 (light vehicle)
 * 
 * Rock Crawler (heavy, torquey):
 *   accelFactor = 0.12 (smooth, controlled)
 *   decelFactor = 0.08 (gentle)
 *   startBoost = 50 (overcome weight/friction)
 * 
 * Scale Truck (moderate):
 *   accelFactor = 0.15 (realistic)
 *   decelFactor = 0.10 (smooth)
 *   startBoost = 35 (balanced)
 * 
 * Drift Car (light, responsive):
 *   accelFactor = 0.22 (quick response)
 *   decelFactor = 0.18 (control slides)
 *   startBoost = 30 (easy wheelspin)
 */

#endif // MODEL_VARIABLES_H
