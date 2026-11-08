//********************************************************************************
//*** ESP-NOW Receiver Component ***
//*** Receives the gamepad controller over ESP-NOW (replaces the PS3 Bluetooth link) ***
//********************************************************************************

//------------------------------------------------------------------------------
// Receive callback - runs in the Wi-Fi task, so keep it short
//------------------------------------------------------------------------------
void onEspNowRecv(const esp_now_recv_info *info, const uint8_t *data, int len) {

  // Ignore anything that is not a controller packet
  if (len != sizeof(struct_message)) return;

  // Lock onto the first controller heard after power-up and ignore all others.
  // This stops a second controller from taking over a car that is being driven.
  if (!txLocked) {
    memcpy(lockedTxMac, info->src_addr, 6);
    txLocked = true;
  } else if (memcmp(lockedTxMac, info->src_addr, 6) != 0) {
    return;
  }

  portENTER_CRITICAL(&rxMux);
  memcpy(&rxPacket, data, sizeof(rxPacket));
  lastPacketTime = millis();
  packetReceived = true;
  portEXIT_CRITICAL(&rxMux);

  // Smoothed signal strength for the controller display
  int rssiNow = info->rx_ctrl->rssi;
  if (!rssiInitialized) {
    smoothedRssi = rssiNow;
    rssiInitialized = true;
  } else {
    smoothedRssi = smoothedRssi * 0.9 + rssiNow * 0.1;
  }
}

//------------------------------------------------------------------------------
// Start ESP-NOW
//------------------------------------------------------------------------------
bool espnowInit() {
  WiFi.mode(WIFI_STA);

  Serial.print("Car MAC address (enter this in the controller): ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    return false;
  }
  esp_now_register_recv_cb(onEspNowRecv);
  return true;
}

//------------------------------------------------------------------------------
// True while packets keep arriving (failsafe after ESPNOW_FAILSAFE_MS)
//------------------------------------------------------------------------------
bool espnowIsConnected() {
  portENTER_CRITICAL(&rxMux);
  unsigned long lastTime = lastPacketTime;
  bool received = packetReceived;
  portEXIT_CRITICAL(&rxMux);

  return received && (millis() - lastTime < ESPNOW_FAILSAFE_MS);
}

//------------------------------------------------------------------------------
// Called every loop: copy the latest packet into ctrl and send telemetry back
//------------------------------------------------------------------------------
void espnowService() {

  // Take a consistent copy of the latest packet
  struct_message pkt;
  portENTER_CRITICAL(&rxMux);
  pkt = rxPacket;
  portEXIT_CRITICAL(&rxMux);

  // Convert 0-255 (128 = centre) to the PS3-style -128..127 range the rest of
  // the sketch was written for, so the motor and steering code is unchanged.
  //   PS3 left stick Y:  stick UP = negative (forward)
  //   PS3 right stick X: stick RIGHT = positive
  ctrl.ly     = 128 - (int)pkt.throttle;   // controller sends stick UP = 255
  ctrl.rx     = (int)pkt.roll - 128;       // controller sends stick RIGHT = 255
  ctrl.turbo  = (pkt.switches & SW_SHOULDER_L) != 0;   // was PS3 L1
  ctrl.switchAUp   = pkt.AUX1 != 0;
  ctrl.switchADown = (pkt.switches & SW_A_DOWN) != 0;

  // If the link has dropped, hold the inputs at neutral
  if (!espnowIsConnected()) {
    ctrl.ly = 0;
    ctrl.rx = 0;
    ctrl.turbo = false;
    ctrl.switchAUp = false;
    ctrl.switchADown = false;
  }

  // Register the locked controller as a peer so telemetry can be sent back
  if (txLocked && !txPeerAdded) {
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, lockedTxMac, 6);
    peer.channel = 0;
    peer.encrypt = false;
    if (esp_now_add_peer(&peer) == ESP_OK) {
      txPeerAdded = true;
      Serial.printf("Controller locked: %02X:%02X:%02X:%02X:%02X:%02X\n",
                    lockedTxMac[0], lockedTxMac[1], lockedTxMac[2],
                    lockedTxMac[3], lockedTxMac[4], lockedTxMac[5]);
    }
  }

  // Telemetry back to the controller at 10 Hz
  if (txPeerAdded && millis() - lastTelemetryTime >= TELEMETRY_INTERVAL_MS) {
    lastTelemetryTime = millis();

    struct_ack ack = {};
    ack.vbat  = (uint8_t)constrain((int)(batteryVoltageCorr * 10.0 + 0.5), 0, 255);
    ack.rssi  = (uint8_t)map(constrain((int)smoothedRssi, -100, -30), -100, -30, 0, 100);
    ack.flags = carStatusFlags | ACK_IS_CAR;
    if (linkWasConnected) ack.flags |= ACK_CAR_LINKED;

    esp_now_send(lockedTxMac, (uint8_t *)&ack, sizeof(ack));
  }
}

//********************************************************************************
//*** ESP-NOW Receiver Notes ***
//********************************************************************************
/*
 * Pairing:
 * 1. Power the car with the Serial Monitor open (115200 baud) and note the line
 *    "Car MAC address (enter this in the controller): XX:XX:XX:XX:XX:XX".
 * 2. Enter that address for this car in the controller's Controller_Config.h.
 * 3. Select the car in the controller menu. The car locks onto the first
 *    controller it hears after power-up and ignores every other controller
 *    until it is switched off and on again.
 *
 * Several cars at once:
 * - Each controller sends only to its selected car's MAC address, so three
 *   controllers can drive three cars at the same time.
 * - If two controllers select the same car, the car stays with the first one.
 *
 * Failsafe:
 * - No valid packet for ESPNOW_FAILSAFE_MS (250 ms) = disconnected.
 * - The main loop then calls emergencyStop(): motor to neutral, steering centred.
 *
 * Telemetry (10 Hz): battery voltage, signal strength and status flags
 * (low battery, critical battery) are sent back for the controller's screen
 * and buzzer. These replace the PS3 controller's LEDs and rumble.
 */
