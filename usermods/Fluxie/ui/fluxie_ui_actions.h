#pragma once

// approximate perceptual lightness with CIE L*, accounting for WLED brightness gamma.
// https://en.wikipedia.org/wiki/CIELAB_color_space
uint8_t FluxieUI::visualBrightnessPercent() const {
  const uint8_t output = gammaCorrectBri ? gamma8(bri) : bri;
  const float luminance = output / 255.0f;
  const float lightness = luminance <= 0.008856f ? 903.3f * luminance : 116.0f * cbrtf(luminance) - 16.0f;
  return constrain(int(roundf(lightness)), 0, 100);
}

// standard uses WLED's raw steps; visual mode makes approximately equal L* steps.
void FluxieUI::adjustBrightness(int delta) {
  if (!visualBrightness) {
    bri = constrain(int(bri) + delta * 8, 0, 255);
  } else {
    const int target = constrain(int(visualBrightnessPercent()) + delta * 3, 0, 100);
    const float fy = (target + 16.0f) / 116.0f;
    const float luminance = target <= 8 ? target / 903.3f : fy * fy * fy;
    const int output = constrain(int(roundf(luminance * 255.0f)), 0, 255);
    if (!gammaCorrectBri) bri = output;
    else {
      // find the nearest WLED input without changing the global gamma setting.
      uint8_t best = 0;
      int error = 256;
      for (int candidate = 0; candidate <= 255; candidate++) {
        const int candidateError = abs(int(gamma8(candidate)) - output);
        if (candidateError < error) { error = candidateError; best = candidate; }
      }
      bri = best;
    }
  }
  stateUpdated(CALL_MODE_DIRECT_CHANGE);
}

// apply contrast as we turn. save after the dial settles.
void FluxieUI::adjustScreenBrightness(int delta) {
  int newContrast = static_cast<int>(contrastValue) + delta;
  if (newContrast < 0) newContrast = 0;
  if (newContrast > 255) newContrast = 255;
  contrastValue = static_cast<uint8_t>(newContrast);
  requestSettingsSave();
  if (display) display->setContrast(contrastValue);
}

// commit the RGB draft on the last digit or when leaving with Back.
void FluxieUI::saveColorEdit(FluxieMenuPage page) {
  if (!weatherPane) return;
  if (page == FluxieMenuPage::PANE_COLOR) weatherPane->colors[weatherPane->pane] = editingColor;
  else weatherPane->solidColor = editingColor;
  requestSettingsSave();
}

float FluxieUI::toDisplayTemp(float celsius) const {
  return useFahrenheit ? (celsius * 9.0f / 5.0f + 32.0f) : celsius;
}

const char* FluxieUI::tempUnitSymbol() const {
  return useFahrenheit ? "F" : "C";
}

float FluxieUI::toDisplayPrecip(float mm) const {
  return useInches ? (mm * 0.0393700787f) : mm;
}

const char* FluxieUI::precipUnitSymbol() const {
  return useInches ? "in" : "mm";
}

float FluxieUI::toDisplayWind(float kmh) const {
  return useMph ? (kmh * 0.621371f) : kmh;
}

const char* FluxieUI::windUnitSymbol() const {
  return useMph ? "mph" : "km/h";
}

// one flow for first use and manual sync. show Wi-Fi setup if we are offline.
void FluxieUI::syncNetworkTime() {
  if (currentScreen != FluxieScreen::CLOCK_SETUP) clockSetupReturnScreen = currentScreen;
  currentScreen = FluxieScreen::CLOCK_SETUP;
  clockSyncRequested = false;
  dirty = true;
  if (WiFi.status() != WL_CONNECTED) return;

  if (!ntpEnabled) {
    ntpEnabled = true;
    requestSettingsSave();
  }
  if (!ntpConnected) ntpConnected = ntpUdp.begin(ntpLocalPort);

  // WLED sends and retries the request. the UI just follows its result.
  // keep the send timestamp: a reply may already be in flight and uses it for latency.
  constexpr uint32_t FORCE_SYNC_AGE_MS = 12UL * 60 * 60 * 1000; // longer than WLED's NTP interval
  clockSyncMarker = millis() - FORCE_SYNC_AGE_MS;
  ntpLastSyncTime = clockSyncMarker;
  clockSyncStartedMs = millis();
  clockSyncRequested = true;
}

// continue after Wi-Fi connects. a successful sync goes straight to the clock.
void FluxieUI::updateClockSetup() {
  if (WiFi.status() != WL_CONNECTED) {
    clockSyncRequested = false;
    return;
  }
  if (!clockSyncRequested) {
    syncNetworkTime();
    display->wake();
    lastActivityMs = millis();
  } else if (ntpLastSyncTime != clockSyncMarker) {
    currentScreen = FluxieScreen::CLOCK;
    display->wake();
    lastActivityMs = millis();
    dirty = true;
  }
}

void FluxieUI::togglePower() {
  toggleOnOff();
  stateUpdated(CALL_MODE_DIRECT_CHANGE);
}

// a short notice over the current page. press or back closes it.
void FluxieUI::showNotice(const char* line1, const char* line2) {
  strlcpy(noticeLine1, line1, sizeof(noticeLine1));
  strlcpy(noticeLine2, line2, sizeof(noticeLine2));
  noticeActive = true;
  if (display && display->sleeping()) {
    display->wake();
  }
  dirty = true;
}

// same factory reset as WLED settings. don't write the old config back before reboot.
void FluxieUI::executeFactoryReset() {
  if (!WLED_FS.format()) {
    showNotice("Reset failed", "Could not clear storage");
    return;
  }
  #ifdef WLED_ADD_EEPROM_SUPPORT
  clearEEPROM();
  #endif
  settingsSavePending = false;
  doSerializeConfig = false;
  doReboot = true;
}

// keep the setup AP active alongside the existing Wi-Fi connection.
void FluxieUI::toggleForceAP() {
  if (apBehavior != AP_BEHAVIOR_ALWAYS) {
    apRestoreBehavior = apBehavior;
    apBehavior = AP_BEHAVIOR_ALWAYS;
    if (!apActive) WLED::instance().initAP();
  } else {
    apBehavior = apRestoreBehavior;
    if (apActive && WiFi.status() == WL_CONNECTED) {
      dnsServer.stop();
      WiFi.softAPdisconnect(true);
      apActive = false;
    }
  }
  requestSettingsSave();
}

// verify both WLED configuration files before restarting.
bool FluxieUI::verifyNetworkReset() {
  if (!requestJSONBufferLock(4)) return false;
  bool configOK = false, securityOK = false;
  File config = WLED_FS.open("/cfg.json", "r");
  if (config) {
    const DeserializationError error = deserializeJson(doc, config);
    config.close();
    if (!error && !doc.overflowed()) {
      JsonObject network = doc["nw"]["ins"][0];
      const char* ssid = network["ssid"];
      JsonArray ip = network["ip"], gateway = network["gw"], subnet = network["sn"];
      configOK = ssid && strcmp(ssid, DEFAULT_CLIENT_SSID) == 0 &&
                 network["pskl"].is<int>() && network["pskl"].as<int>() == 0 &&
                 ip.size() == 4 && gateway.size() == 4 && subnet.size() == 4 &&
                 doc["ap"]["behav"].is<int>() && doc["ap"]["behav"].as<int>() == AP_BEHAVIOR_NO_CONN &&
                 doc["ap"]["hide"].is<int>() && doc["ap"]["hide"].as<int>() == 0;
      for (uint8_t i = 0; configOK && i < 4; i++) {
        configOK = ip[i].is<int>() && ip[i].as<int>() == 0 &&
                   gateway[i].is<int>() && gateway[i].as<int>() == 0 &&
                   subnet[i].is<int>() && subnet[i].as<int>() == (i == 3 ? 0 : 255);
      }
    }
  }
  doc.clear();
  File security = WLED_FS.open("/wsec.json", "r");
  if (security) {
    const DeserializationError error = deserializeJson(doc, security);
    security.close();
    if (!error && !doc.overflowed()) {
      const char* password = doc["nw"]["ins"][0]["psk"];
      securityOK = password && password[0] == 0;
    }
  }
  doc.clear();
  releaseJSONBufferLock();
  return configOK && securityOK;
}

// clear station settings and make the existing setup AP discoverable.
void FluxieUI::executeNetworkReset() {
  char previousSSID[sizeof(clientSSID)], previousPassword[sizeof(clientPass)];
  strlcpy(previousSSID, clientSSID, sizeof(previousSSID));
  strlcpy(previousPassword, clientPass, sizeof(previousPassword));
  const IPAddress previousIP = staticIP, previousGateway = staticGateway, previousSubnet = staticSubnet;
  const uint8_t previousBehavior = apBehavior, previousHide = apHide;

  strlcpy(clientSSID, DEFAULT_CLIENT_SSID, sizeof(clientSSID));
  clientPass[0] = 0;
  staticIP = IPAddress(0, 0, 0, 0);
  staticGateway = IPAddress(0, 0, 0, 0);
  staticSubnet = IPAddress(255, 255, 255, 0);
  apBehavior = AP_BEHAVIOR_NO_CONN;
  apHide = 0;
  settingsSavePending = false;
  serializeConfig();

  if (verifyNetworkReset()) {
    doReboot = true;
  } else {
    strlcpy(clientSSID, previousSSID, sizeof(clientSSID));
    strlcpy(clientPass, previousPassword, sizeof(clientPass));
    staticIP = previousIP;
    staticGateway = previousGateway;
    staticSubnet = previousSubnet;
    apBehavior = previousBehavior;
    apHide = previousHide;
    doSerializeConfig = true;
    showNotice("Reset failed", "Check storage");
  }
  volatile char* wipe = previousPassword;
  for (size_t i = 0; i < sizeof(previousPassword); i++) wipe[i] = 0;
}

// read the current effective offset, including any region rule already configured.
int FluxieUI::timezoneOffsetMinutes() {
  updateLocalTime();
  const int32_t seconds = static_cast<int32_t>(localTime - toki.second());
  // round to a minute so a clock tick between reads cannot shift the offset.
  return (seconds >= 0 ? seconds + 30 : seconds - 30) / 60;
}

// fixed offsets in GMT order. fractional entries correspond to actual timezones.
// reference: https://data.iana.org/time-zones/tzdb/zone1970.tab
const FluxieUI::TimezoneOption* FluxieUI::timezoneOptions(uint8_t& count) {
  static const TimezoneOption options[] = {
    {-720, "Baker Island"},
    {-660, "Midway"},
    {-600, "Hawaii"},
    {-570, "Marquesas"},
    {-540, "Alaska"},
    {-480, "Pacific"},
    {-420, "Mountain"},
    {-360, "Central"},
    {-300, "Eastern"},
    {-240, "Atlantic"},
    {-210, "Newfoundland"},
    {-180, "Argentina"},
    {-150, "Newfoundland summer"},
    {-120, "South Georgia"},
    {-60, "Azores"},
    {0, "GMT / UTC"},
    {60, "Central Europe"},
    {120, "Eastern Europe"},
    {180, "East Africa"},
    {210, "Iran"},
    {240, "Gulf"},
    {270, "Afghanistan"},
    {300, "Pakistan"},
    {330, "India"},
    {345, "Nepal"},
    {360, "Bangladesh"},
    {390, "Myanmar"},
    {420, "Thailand"},
    {480, "China"},
    {525, "Eucla"},
    {540, "Japan"},
    {570, "Australia central"},
    {600, "Australia eastern"},
    {630, "Lord Howe"},
    {660, "Solomon Islands"},
    {720, "New Zealand"},
    {765, "Chatham"},
    {780, "Tonga"},
    {825, "Chatham summer"},
    {840, "Line Islands"}
  };
  count = sizeof(options) / sizeof(options[0]);
  return options;
}

void FluxieUI::setTimezone(int minutes) {
  currentTimezone = 0;
  utcOffsetSecs = minutes * 60;
  updateLocalTime();
  calculateSunriseAndSunset();
  setCountdown();
  requestSettingsSave();
}

// ease toward a pixel position, including the last pixel. no floating point needed.
int FluxieUI::approach(int current, int target) {
  const int distance = target - current;
  if (distance > 0) return current + (distance + 1) / 2;
  return current - (-distance + 1) / 2;
}

// map slider positions to 30-second, one-minute, then five-minute increments.
uint32_t FluxieUI::timeoutForSlot(uint8_t slot) {
  if (slot < 10) return uint32_t(slot + 1) * 30000UL;
  if (slot < 20) return 300000UL + uint32_t(slot - 9) * 60000UL;
  if (slot < TIMEOUT_UNLIMITED_SLOT) return 900000UL + uint32_t(slot - 19) * 300000UL;
  return 0; // zero is WLED's existing unlimited setting
}

// locate the next slider mark for display, preserving custom saved durations.
uint8_t FluxieUI::timeoutSlot(uint32_t timeoutMs) {
  if (!timeoutMs) return TIMEOUT_UNLIMITED_SLOT;
  for (uint8_t slot = 0; slot < TIMEOUT_UNLIMITED_SLOT; slot++) {
    if (timeoutMs <= timeoutForSlot(slot)) return slot;
  }
  return TIMEOUT_UNLIMITED_SLOT - 1;
}

// move to the next duration; unlimited needs explicit confirmation.
void FluxieUI::adjustDisplayTimeout(int direction) {
  if (direction > 0) {
    if (!displayTimeoutMs) return;
    for (uint8_t slot = 0; slot < TIMEOUT_UNLIMITED_SLOT; slot++) {
      const uint32_t next = timeoutForSlot(slot);
      if (next > displayTimeoutMs) {
        displayTimeoutMs = next;
        requestSettingsSave();
        return;
      }
    }
    timeoutConfirmPending = true;
    timeoutConfirmAccept = false;
  } else if (direction < 0) {
    if (!displayTimeoutMs) {
      displayTimeoutMs = timeoutForSlot(TIMEOUT_UNLIMITED_SLOT - 1);
    } else {
      uint32_t next = timeoutForSlot(0);
      for (uint8_t slot = 1; slot < TIMEOUT_UNLIMITED_SLOT; slot++) {
        const uint32_t candidate = timeoutForSlot(slot);
        if (candidate >= displayTimeoutMs) break;
        next = candidate;
      }
      if (next == displayTimeoutMs) return;
      displayTimeoutMs = next;
    }
    requestSettingsSave();
  }
}

// coalesce dial changes so flash writes do not interrupt every click.
void FluxieUI::requestSettingsSave() {
  settingsSavePending = true;
  settingsChangedMs = millis();
}

// the usermod calls this even when its display is disabled.
void FluxieUI::saveSettingsIfIdle() {
  if (!settingsSavePending || millis() - settingsChangedMs < 750) return;
  settingsSavePending = false;
  doSerializeConfig = true;
}
