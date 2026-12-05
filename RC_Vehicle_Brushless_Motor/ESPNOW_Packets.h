#ifndef ESPNOW_PACKETS_H
#define ESPNOW_PACKETS_H

//********************************************************************************
// ESP-NOW PACKET FORMAT - shared by the gamepad controller, the RC cars and the
// MultiWii drone (ESP_NOW_RX.cpp). The same file is used in the controller sketch.
// Do NOT reorder or resize these structures: the drone expects exactly 7 and 11 bytes.
//********************************************************************************

#include <stdint.h>

// Controller -> vehicle (7 bytes, sent 50 times a second)
typedef struct __attribute__((packed)) struct_message {
  uint8_t throttle;  // Left stick Y   0-255, 128 = centre, stick UP    = 255
  uint8_t yaw;       // Left stick X   0-255, 128 = centre, stick RIGHT = 255
  uint8_t pitch;     // Right stick Y  0-255, 128 = centre, stick UP    = 255
  uint8_t roll;      // Right stick X  0-255, 128 = centre, stick RIGHT = 255
  uint8_t AUX1;      // Switch A in its UP position: 1 = on, 0 = off
  uint8_t AUX2;      // Switch B in its UP position: 1 = on, 0 = off
  uint8_t switches;  // Button bits, see SW_ defines below
} struct_message;

// Vehicle -> controller (11 bytes, sent 10 times a second)
typedef struct __attribute__((packed)) struct_ack {
  uint8_t vbat;      // Vehicle battery in 0.1 V units (78 = 7.8 V)
  uint8_t rssi;      // Signal strength at the vehicle, 0-100 %
  int16_t heading;   // Drone only (cars send 0)
  int16_t pitch;     // Drone only
  int16_t roll;      // Drone only
  int16_t alt;       // Drone only
  uint8_t flags;     // See ACK_ defines below
} struct_ack;

// struct_message.switches bits.
// Bits 0 and 1 are what the drone already reads (AUX3 / AUX4); the drone ignores the rest.
#define SW_CLICK_L     0x01  // Left stick click
#define SW_CLICK_R     0x02  // Right stick click
#define SW_A_DOWN      0x04  // Switch A in its DOWN position
#define SW_B_DOWN      0x08  // Switch B in its DOWN position
#define SW_SHOULDER_L  0x10  // Left shoulder button  (car: turbo)
#define SW_SHOULDER_R  0x20  // Right shoulder button
#define SW_TOP_1       0x40  // Top button 1 (used by the controller menu, normally sent as 0)
#define SW_TOP_2       0x80  // Top button 2 (used by the controller menu, normally sent as 0)

// struct_ack.flags. The drone uses bits 0-3 (armed, angle, horizon, baro) and never sets bit 7.
#define ACK_CAR_LINKED     0x01  // Car is receiving controller packets
#define ACK_CAR_BATT_LOW   0x10  // Car battery low - charge soon
#define ACK_CAR_BATT_CRIT  0x20  // Car battery critical - car has stopped itself
#define ACK_IS_CAR         0x80  // Set by cars so the controller knows how to read the flags

// Car -> everyone (15 bytes, broadcast once a second): "I am here, this is my name".
// Controllers list the cars they hear on the Connect screen; the car's MAC address
// comes with the message itself, so none has to be typed in.
// The size is deliberately different from the 7- and 11-byte packets above, so the
// drone and the older transmitters (which check the length) ignore it.
#define BEACON_MAGIC     0xC5
#define BEACON_NAME_LEN  12
typedef struct __attribute__((packed)) struct_beacon {
  uint8_t magic;                  // Always BEACON_MAGIC
  uint8_t flags;                  // See BEACON_ defines below
  uint8_t vbat;                   // Car battery in 0.1 V units
  char    name[BEACON_NAME_LEN];  // Car name, padded with zeros (no terminator if 12 long)
} struct_beacon;

// struct_beacon.flags
#define BEACON_IN_USE    0x01  // A controller is driving this car right now

static_assert(sizeof(struct_message) == 7, "struct_message must stay 7 bytes (drone compatibility)");
static_assert(sizeof(struct_ack) == 11, "struct_ack must stay 11 bytes (drone compatibility)");
static_assert(sizeof(struct_beacon) == 15, "struct_beacon must stay 15 bytes (must differ from the other packets)");

#endif // ESPNOW_PACKETS_H
