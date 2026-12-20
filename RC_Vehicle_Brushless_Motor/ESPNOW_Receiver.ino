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

  // Lock onto the first controller heard while the car is free and ignore all
  // others. This stops a second controller from taking over a car that is being
  // driven. espnowService() frees the car again after ESPNOW_LOCK_RELEASE_MS
  // without packets.
  portENTER_CRITICAL(&rxMux);
  if (!txLocked) {
    memcpy(lockedTxMac, info->src_addr, 6);
    txLocked = true;
  }
  bool fromMyController = (memcmp(lockedTxMac, info->src_addr, 6) == 0);
  if (fromMyController) {
    memcpy(&rxPacket, data, sizeof(rxPacket));
    lastPacketTime = millis();
    packetReceived = true;
  }
  portEXIT_CRITICAL(&rxMux);
  if (!fromMyController) return;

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
  // Several of these MiniKits shipped with a blank MAC eFuse and report
  // 00:00:00:00:00:00.  ESP-NOW cannot register peers against an all-zero
  // address and the car resets the moment a controller connects.  Apply the
  // vehicle's own locally-administered address BEFORE Wi-Fi starts - after
  // WiFi.mode() it is too late, the stack has already taken the base MAC.
  uint8_t customMac[6] = MV_MAC;
  esp_base_mac_addr_set(customMac);

  WiFi.mode(WIFI_STA);

  Serial.print("Car MAC address: ");
  Serial.println(WiFi.macAddress());
  if (WiFi.macAddress() == "00:00:00:00:00:00") {
    Serial.println("⚠️  MAC is still all zeros - esp_base_mac_addr_set() did not take");
  }

  if (esp_now_init() != ESP_OK) {
    return false;
  }
  esp_now_register_recv_cb(onEspNowRecv);

  // Broadcast address, used for the once-a-second "I am here" announcement
  esp_now_peer_info_t everyone = {};
  memcpy(everyone.peer_addr, BROADCAST_MAC, 6);
  everyone.channel = 0;
  everyone.encrypt = false;
  if (esp_now_add_peer(&everyone) != ESP_OK) {
    Serial.println("WARNING: could not set up the announcement - controllers will not list this car");
  }
  Serial.printf("Announcing as \"%s\" - select it on the controller's Connect screen\n", VEHICLE.name);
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
  ctrl.revClick    = (pkt.switches & SW_CLICK_L) != 0;   // arms reverse, see BLDC_move()

  // If the link has dropped, hold the inputs at neutral
  if (!espnowIsConnected()) {
    ctrl.ly = 0;
    ctrl.rx = 0;
    ctrl.turbo = false;
    ctrl.switchAUp = false;
    ctrl.switchADown = false;
    ctrl.revClick = false;
  }

  // Free the car when its controller has gone quiet (switched off, out of range,
  // or it selected another car), so a different controller can take it.
#if ESPNOW_LOCK_RELEASE_MS > 0
  if (txLocked) {
    uint8_t oldMac[6];
    portENTER_CRITICAL(&rxMux);
    bool released = packetReceived && (millis() - lastPacketTime > ESPNOW_LOCK_RELEASE_MS);
    if (released) {
      memcpy(oldMac, lockedTxMac, 6);
      txLocked = false;
      packetReceived = false;
    }
    portEXIT_CRITICAL(&rxMux);
    if (released) {
      if (txPeerAdded) {
        esp_now_del_peer(oldMac);
        txPeerAdded = false;
      }
      rssiInitialized = false;
      Serial.println("Controller released - car is free for any controller");
    }
  }
#endif

  // Announce this car once a second so controllers can list it by name.
  // The flag tells them whether a controller is already driving it.
  if (millis() - lastBeaconTime >= BEACON_INTERVAL_MS) {
    lastBeaconTime = millis();

    struct_beacon beacon = {};
    beacon.magic = BEACON_MAGIC;
    beacon.flags = txLocked ? BEACON_IN_USE : 0;
    beacon.vbat  = (uint8_t)constrain((int)(batteryVoltageCorr * 10.0 + 0.5), 0, 255);
    strncpy(beacon.name, VEHICLE.name, BEACON_NAME_LEN);

    esp_now_send(BROADCAST_MAC, (uint8_t *)&beacon, sizeof(beacon));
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
 * Connecting (no addresses to enter):
 * 1. Switch the car on. Once a second it broadcasts a 15-byte announcement with
 *    its name (VEHICLE.name in Model_Variables.h) and whether it is in use.
 * 2. The controller starts on its Connect screen and lists the cars it hears.
 *    Select one with OK.
 * 3. The car locks onto that controller and ignores every other controller.
 *    Its announcements now say "in use", which the other controllers show.
 * 4. When its controller has been silent for ESPNOW_LOCK_RELEASE_MS (3 s) the
 *    car is free again and any controller can select it.
 *
 * Several cars at once:
 * - Each controller sends only to its selected car's MAC address, so three
 *   controllers can drive three cars at the same time.
 * - A car that is being driven cannot be taken over: controllers refuse to
 *   select a car marked "in use", and the car ignores other controllers anyway.
 *
 * Failsafe:
 * - No valid packet for ESPNOW_FAILSAFE_MS (250 ms) = disconnected.
 * - The main loop then calls emergencyStop(): motor to neutral, steering centred.
 *
 * Telemetry (10 Hz): battery voltage, signal strength and status flags
 * (low battery, critical battery) are sent back for the controller's screen
 * and buzzer. These replace the PS3 controller's LEDs and rumble.
 */
