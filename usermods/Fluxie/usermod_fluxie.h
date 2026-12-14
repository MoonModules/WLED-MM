#pragma once

#include "wled.h"

#include "hardware/fluxie_config.h"
#include "hardware/fluxie_display.h"
#include "hardware/fluxie_input.h"
#include "weather/fluxie_weather.h"
#include "ui/fluxie_ui.h"

class FluxieUsermod : public Usermod {
public:
  #if defined(_MoonModules_WLED_)
  FluxieUsermod(const char *name = "Fluxie", bool enabled = true):Usermod(name, enabled) {}
  #else
  FluxieUsermod() {}
  #endif

  // bring up the shared bus, display, buttons, and weather.
  void setup() override {
    // new setups start at Eastern standard time; saved timezone choices take precedence.
    if (!hasSavedConfig && currentTimezone == 0 && utcOffsetSecs == 0) {
      utcOffsetSecs = -5 * 60 * 60;
      updateLocalTime();
      doSerializeConfig = true;
    }
    // fluxie hardware enable
    enableOutput();
    weatherPane.begin();
    if (weatherPane.savedMode != 255) weatherPane.applyMode(weatherPane.savedMode);
    display.begin();
    display.setContrast(contrast);
    display.showSplashScreen();
    input.begin();
    if (zipCode[0] != '\0') {
      weather.setZipCode(zipCode);
    } else {
      weather.setCoordinates(latitude, longitude);
    }
    weather.begin();
    ui.begin(&display, &weather, &weatherPane);
    ui.setContrast(contrast);
    ui.setTimeout(displayTimeoutSec * 1000UL);

    DEBUG_PRINTLN(F("*** FLUXIE USERMOD INITIALIZED ***"));
  }

  // apply input, collect weather, then redraw if needed.
  void loop() override {
    input.update();
    // catch up without drawing between clicks. discard events while the usermod is off.
    for (uint8_t i = 0; i < 16; i++) {
      const FluxieInputEvent event = input.getEvent();
      if (event == FluxieInputEvent::NONE) break;
      if (enabled) ui.handleInput(event);
      if (doReboot) break;
    }
    ui.saveSettingsIfIdle();
    weather.loop(enabled);
    weatherPane.update(weather.get(), enabled, ui.visualBrightness);
    if (!enabled) return;
    if (digitalRead(FLUXIE_ENABLE_PIN) != LOW) enableOutput();
    ui.loop();
  }

  void onStateChange(uint8_t mode) override {
    (void)mode;
    enableOutput();
    // keep a saved Fluxie mode from overriding a later WLED effect selection.
    if (weatherPane.modeId() != 255) {
      const uint8_t current = strip.getMainSegment().mode;
      uint8_t choice = 255;
      for (uint8_t i = 0; i < 3; i++) {
        if (weatherPane.modeIdForChoice(i) == current) { choice = i; break; }
      }
      if (choice != weatherPane.savedMode) {
        weatherPane.savedMode = choice;
        doSerializeConfig = true;
      }
    }
    ui.invalidate();
  }

  void addToConfig(JsonObject& root) override {
    JsonObject top = root.createNestedObject(F("Fluxie"));
    top[F("enabled")] = enabled;
    top[F("contrast")] = ui.getContrast();
    top[F("timeout_s")] = ui.getTimeout() / 1000UL;
    top[F("zip_code")] = weather.getZipCode()[0] ? weather.getZipCode() : zipCode;
    top[F("latitude")] = weather.getLatitude();
    top[F("longitude")] = weather.getLongitude();
    top[F("use_fahrenheit")] = ui.useFahrenheit;
    top[F("use_inches")] = ui.useInches;
    top[F("use_mph")] = ui.useMph;
    top[F("use_12hour")] = ui.use12Hour;
    top[F("visual_brightness")] = ui.visualBrightness;
    top[F("ap_restore_behavior")] = ui.apRestoreBehavior;
    top[F("date_style")] = ui.clockDateFormat;
    top[F("follow_hand")] = ui.clockFollowHand;
    top[F("follow_distance")] = ui.clockFollowDistance;
    top[F("hands_visible")] = ui.clockHandsVisible;
    top[F("hands_tapered")] = ui.clockHandsTapered;
    top[F("hands_thickness")] = ui.clockHandThickness;
    top[F("hands_seconds")] = ui.clockSeconds;
    top[F("digit_border")] = ui.clockDigitBorder;
    top[F("last_menu")] = ui.getLastMenu();
    JsonObject light = top.createNestedObject(F("light"));
    if (weatherPane.savedMode != 255) light[F("mode")] = weatherPane.savedMode;
    light[F("solid_red")] = (weatherPane.solidColor >> 16) & 255;
    light[F("solid_green")] = (weatherPane.solidColor >> 8) & 255;
    light[F("solid_blue")] = weatherPane.solidColor & 255;
    JsonObject weatherOptions = top.createNestedObject(F("weather_options"));
    weatherOptions[F("blend_conditions")] = weatherPane.blendConditions;
    weatherOptions[F("effect")] = weatherPane.weatherEffect;
    weatherOptions[F("blend_speed")] = weatherPane.blendSpeed;
    for (uint8_t i = 0; i < FluxieWeatherPane::PANE_COUNT; i++) {
      char key[12];
      snprintf(key, sizeof(key), "pane_%02u", unsigned(i + 1));
      JsonObject pane = top.createNestedObject(key);
      pane[F("weather")] = weatherPane.conditions[i];
      pane[F("red")] = (weatherPane.colors[i] >> 16) & 255;
      pane[F("green")] = (weatherPane.colors[i] >> 8) & 255;
      pane[F("blue")] = weatherPane.colors[i] & 255;
    }
  }

  // keep the existing config keys. an empty ZIP selects direct coordinates.
  bool readFromConfig(JsonObject& root) override {
    // set startup brightness only when WLED creates a new configuration.
    if (root.isNull()) {
      briS = 255;
      return false;
    }
    JsonObject top = root[F("Fluxie")];
    if (top.isNull()) return false;
    hasSavedConfig = true;

    bool prevEnabled = enabled;
    enabled = top[F("enabled")] | enabled;
    contrast = top[F("contrast")] | contrast;
    displayTimeoutSec = top[F("timeout_s")] | displayTimeoutSec;
    // keep the millisecond conversion below within uint32_t range.
    if (displayTimeoutSec > UINT32_MAX / 1000UL) displayTimeoutSec = UINT32_MAX / 1000UL;
    const char* z = top[F("zip_code")];
    if (z) strlcpy(zipCode, z, sizeof(zipCode));
    if (zipCode[0]) {
      weather.setZipCode(zipCode);
    } else {
      latitude = top[F("latitude")] | latitude;
      longitude = top[F("longitude")] | longitude;
      weather.setCoordinates(latitude, longitude);
    }

    ui.useFahrenheit = top[F("use_fahrenheit")] | ui.useFahrenheit;
    ui.useInches = top[F("use_inches")] | ui.useInches;
    ui.useMph = top[F("use_mph")] | ui.useMph;
    ui.use12Hour = top[F("use_12hour")] | ui.use12Hour;
    ui.visualBrightness = top[F("visual_brightness")] | ui.visualBrightness;
    const int apRestoreBehavior = top[F("ap_restore_behavior")] | int(ui.apRestoreBehavior);
    if (apRestoreBehavior >= AP_BEHAVIOR_BOOT_NO_CONN && apRestoreBehavior <= AP_BEHAVIOR_TEMPORARY && apRestoreBehavior != AP_BEHAVIOR_ALWAYS)
      ui.apRestoreBehavior = apRestoreBehavior;
    const int dateFormat = top[F("date_style")] | int(ui.clockDateFormat);
    ui.clockDateFormat = constrain(dateFormat, 0, 1);
    const int followHand = top[F("follow_hand")] | int(ui.clockFollowHand);
    ui.clockFollowHand = constrain(followHand, 0, 3);
    const int followDistance = top[F("follow_distance")] | int(ui.clockFollowDistance);
    ui.clockFollowDistance = constrain(followDistance, 0, 100);
    ui.clockHandsVisible = top[F("hands_visible")] | ui.clockHandsVisible;
    ui.clockHandsTapered = top[F("hands_tapered")] | ui.clockHandsTapered;
    const int handThickness = top[F("hands_thickness")] | int(ui.clockHandThickness);
    ui.clockHandThickness = constrain(handThickness, 1, 3);
    ui.clockSeconds = top[F("hands_seconds")] | ui.clockSeconds;
    const int digitBorder = top[F("digit_border")] | int(ui.clockDigitBorder);
    ui.clockDigitBorder = constrain(digitBorder, 0, 3);
    const char* lastMenu = top[F("last_menu")];
    ui.setLastMenu(lastMenu);
    // keep the prior logical mode when upgrading from the original pane settings.
    JsonObject light = top[F("light")];
    JsonObject legacy = top[F("weather_pane")];
    const int mode = light.isNull() ? (legacy[F("mode")] | 255) : (light[F("mode")] | 255);
    weatherPane.savedMode = mode >= 0 && mode <= 2 ? mode : 255;
    auto readChannel = [](JsonVariant value, uint8_t fallback) -> uint8_t {
      if (!value.is<int>()) return fallback;
      return constrain(value.as<int>(), 0, 255);
    };
    if (!light.isNull()) {
      const uint32_t c = weatherPane.solidColor;
      weatherPane.solidColor = (uint32_t(readChannel(light[F("solid_red")], (c >> 16) & 255)) << 16) |
                               (uint32_t(readChannel(light[F("solid_green")], (c >> 8) & 255)) << 8) |
                               readChannel(light[F("solid_blue")], c & 255);
    }
    JsonObject weatherOptions = top[F("weather_options")];
    if (!weatherOptions.isNull()) {
      weatherPane.blendConditions = weatherOptions[F("blend_conditions")] | weatherPane.blendConditions;
      if (weatherOptions[F("blend_speed")].is<int>()) weatherPane.blendSpeed = constrain(weatherOptions[F("blend_speed")].as<int>(), 1, 10);
      if (weatherOptions[F("effect")].is<int>()) {
        const int effect = weatherOptions[F("effect")];
        if (effect >= 0 && effect < FluxieWeatherPane::WEATHER_EFFECT_COUNT) weatherPane.weatherEffect = effect;
      }
    }
    for (uint8_t i = 0; i < FluxieWeatherPane::PANE_COUNT; i++) {
      char key[12];
      snprintf(key, sizeof(key), "pane_%02u", unsigned(i + 1));
      JsonObject pane = top[key];
      if (pane.isNull()) continue;
      if (pane[F("weather")].is<int>()) {
        const int condition = pane[F("weather")];
        if (condition >= 0 && condition < FluxieWeatherPane::CONDITION_COUNT) weatherPane.conditions[i] = condition;
      }
      const uint32_t c = weatherPane.colors[i];
      weatherPane.colors[i] = (uint32_t(readChannel(pane[F("red")], (c >> 16) & 255)) << 16) |
                              (uint32_t(readChannel(pane[F("green")], (c >> 8) & 255)) << 8) |
                              readChannel(pane[F("blue")], c & 255);
    }

    if (enabled && !prevEnabled) {
      enableOutput();
    }

    ui.setContrast(contrast);
    ui.setTimeout(displayTimeoutSec * 1000UL);

    return true;
  }

  // a compact weather and location summary for WLED's info page.
  void addToJsonInfo(JsonObject& root) override {
    JsonObject user = root[F("u")];
    if (user.isNull()) user = root.createNestedObject(F("u"));

    JsonArray inputDrops = user.createNestedArray(F("Fluxie Input queue drops"));
    inputDrops.add(input.droppedEvents());

    JsonArray paneStatus = user.createNestedArray(F("Fluxie Weather pane"));
    paneStatus.add(weatherPane.status(enabled));

    JsonArray arr = user.createNestedArray(F("Fluxie Weather"));
    if (weather.get().valid) {
      char buf[64];
      snprintf(buf, sizeof(buf), "%.1f%s - %s (Updated %lus ago)",
        ui.toDisplayTemp(weather.get().temperature),
        ui.tempUnitSymbol(),
        weather.get().description,
        (millis() - weather.get().updated) / 1000UL);
      arr.add(buf);
    } else if (weather.get().errorMessage[0] != '\0') {
      arr.add(weather.get().errorMessage);
    } else {
      arr.add("Idle / Initializing");
    }

    JsonArray aqi = user.createNestedArray(F("Fluxie AQI"));
    if (weather.get().airQualityValid) {
      char aqiBuf[24];
      snprintf(aqiBuf, sizeof(aqiBuf), "US AQI: %u", unsigned(weather.get().airQualityIndex));
      aqi.add(aqiBuf);
    } else if (weather.get().airQualityError[0]) {
      aqi.add(weather.get().airQualityError);
    } else {
      aqi.add("Unavailable");
    }

    JsonArray loc = user.createNestedArray(F("Fluxie Location"));
    char locBuf[64];
    snprintf(locBuf, sizeof(locBuf), "ZIP: %s | Lat: %.4f, Lon: %.4f",
      weather.getZipCode()[0] ? weather.getZipCode() : "None",
      weather.getLatitude(),
      weather.getLongitude());
    loc.add(locBuf);
  }

  uint16_t getId() override {
    return USERMOD_ID_UNSPECIFIED;
  }

private:
  #if !defined(_MoonModules_WLED_)
  bool enabled = true;
  static const char _name[];
  #endif

  bool hasSavedConfig = false;
  uint8_t contrast = FLUXIE_DEFAULT_CONTRAST;
  uint32_t displayTimeoutSec = 60;
  char zipCode[16] = "10001";
  float latitude = 51.5074f;
  float longitude = -0.1278f;

  FluxieDisplay display;
  FluxieInput input;
  FluxieWeather weather;
  FluxieWeatherPane weatherPane;
  FluxieUI ui;

  void enableOutput() {
    pinMode(FLUXIE_ENABLE_PIN, OUTPUT);
    digitalWrite(FLUXIE_ENABLE_PIN, LOW);
  }

};

#if !defined(_MoonModules_WLED_)
 const char FluxieUsermod::_name[] PROGMEM = "Fluxie";
 static FluxieUsermod fluxieUsermod;
 REGISTER_USERMOD(fluxieUsermod);
#endif
