#pragma once

#include "wled.h"
#include "fluxie_weather.h"
#include <atomic>

class FluxieWeatherPane;
static FluxieWeatherPane* fluxieWeatherPaneInstance = nullptr;
static uint16_t modeFluxieWeatherPane();
static uint16_t modeFluxieSolidPane();
static uint16_t modeFluxieDemoPane();
static const char fluxieWeatherModeData[] PROGMEM = "Weather Pane@;;;2";
static const char fluxieSolidModeData[] PROGMEM = "Solid Pane@;;;2";
static const char fluxieDemoModeData[] PROGMEM = "Pane Demo@;;;2";

// settings and a thread-safe snapshot for the WLED weather effect.
class FluxieWeatherPane {
public:
  static constexpr uint8_t PANE_COUNT = 10;
  static constexpr uint8_t FOG = 10;
  static constexpr uint8_t WIND = 11;
  static constexpr uint8_t AQI = 12;
  static constexpr uint8_t SEVERE_WEATHER = 13;
  static constexpr uint8_t CONDITION_COUNT = 14;
  static constexpr float WIND_THRESHOLD_KMH = 30.0f;
  static constexpr uint16_t AQI_THRESHOLD = 101;
  uint8_t pane = 0; // currently edited pane
  uint8_t savedMode = 1; // start in weather mode when there is no saved choice
  uint8_t conditions[PANE_COUNT] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  uint32_t colors[PANE_COUNT] = {0xFFB020, 0xFFE090, 0xC0D8FF, 0x7080C0, 0x4040A0, 0x3090FF, 0xA050FF, 0xD8F0FF, 0x70C0FF, 0x80E0FF};
  uint32_t solidColor = 0xFFFFFF;
  bool blendConditions = true;
  uint8_t weatherEffect = 3; // 0 steady, 1 breathe, 2 wave, 3 color roll
  uint8_t blendSpeed = 5; // 1 slowest, 10 fastest
  static constexpr uint8_t WEATHER_EFFECT_COUNT = 4;

  // register WLED effects and retain the slots WLED assigned.
  void begin() {
    if (fluxieWeatherPaneInstance == this) return;
    fluxieWeatherPaneInstance = this;
    strip.addEffect(255, modeFluxieWeatherPane, fluxieWeatherModeData);
    strip.addEffect(255, modeFluxieSolidPane, fluxieSolidModeData);
    strip.addEffect(255, modeFluxieDemoPane, fluxieDemoModeData);
    for (uint16_t i = 1; i < strip.getModeCount(); i++) {
      if (strip.getModeData(i) == fluxieWeatherModeData) effectId = i;
      if (strip.getModeData(i) == fluxieSolidModeData) solidEffectId = i;
      if (strip.getModeData(i) == fluxieDemoModeData) demoEffectId = i;
    }
  }

  uint8_t modeId() const { return effectId; }
  uint8_t modeIdForChoice(uint8_t choice) const {
    return choice == 0 ? solidEffectId : choice == 1 ? effectId : choice == 2 ? demoEffectId : 255;
  }

  // apply a saved logical choice after effect slots have been registered.
  bool applyMode(uint8_t choice) {
    const uint8_t id = modeIdForChoice(choice);
    if (id == 255) return false;
    for (uint16_t i = 0; i < strip.getSegmentsNum(); i++) {
      Segment& segment = strip.getSegment(i);
      if (segment.isActive()) segment.setMode(id);
    }
    savedMode = choice;
    stateUpdated(CALL_MODE_DIRECT_CHANGE);
    return true;
  }

  static const char* conditionName(uint8_t condition) {
    static const char* const names[] = {"Sun", "Partly cloudy", "Cloudy", "Cloudy night", "Night", "Rain", "Thunder", "Snow", "Drizzle", "Freezing rain", "Fog", "Wind", "AQI", "Severe weather"};
    return condition < CONDITION_COUNT ? names[condition] : "Unknown";
  }

  // WMO weather codes: https://open-meteo.com/en/docs#weathervariables
  static int conditionForWeather(uint16_t code, bool day) {
    if (code == 45 || code == 48) return FOG;
    if (code == 0) return day ? 0 : 4;
    if (code == 1 || code == 2) return day ? 1 : 3;
    if (code == 3) return day ? 2 : 3;
    if (code == 56 || code == 57 || code == 66 || code == 67) return 9;
    if (code >= 51 && code <= 55) return 8;
    if ((code >= 61 && code <= 65) || (code >= 80 && code <= 82)) return 5;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return 7;
    if (code >= 95 && code <= 99) return 6;
    return -1;
  }

  // match independent live signals in addition to the current WMO condition.
  static bool conditionMatches(uint8_t assigned, int condition, const FluxieWeatherData& weather) {
    if (assigned <= FOG) return condition == assigned;
    if (assigned == WIND) return weather.windSpeedValid && weather.windSpeed >= WIND_THRESHOLD_KMH;
    if (assigned == AQI) return weather.airQualityValid && weather.airQualityIndex >= AQI_THRESHOLD;
    if (assigned == SEVERE_WEATHER)
      return weather.weatherCodeValid && weather.weatherCode >= 95 && weather.weatherCode <= 99;
    return false;
  }

  static const char* weatherEffectName(uint8_t effect) {
    static const char* const names[] = {"Steady", "Breathe", "Wave", "Color roll"};
    return effect < WEATHER_EFFECT_COUNT ? names[effect] : "Steady";
  }

  // intermediate conditions may be represented by their two neighboring panes.
  static bool blendPair(int condition, uint8_t& first, uint8_t& second) {
    switch (condition) {
      case 1: first = 0; second = 2; return true; // partly cloudy: sun / cloud
      case 3: first = 4; second = 2; return true; // cloudy night: night / cloud
      case 8: first = 2; second = 5; return true; // drizzle: cloud / rain
      case 9: first = 5; second = 7; return true; // freezing rain: rain / snow
      default: return false;
    }
  }

  // publish independent atomic snapshots so rendering never reads settings mid-edit.
  void update(const FluxieWeatherData& weather, bool modEnabled, bool visualBrightness) {
    // Only clear and cloudy sky codes need day/night to choose a pane.
    const int condition = weather.valid && weather.weatherCodeValid &&
                          (weather.dayValid || weather.weatherCode > 3) ?
                          conditionForWeather(weather.weatherCode, weather.isDay) : -1;
    uint8_t groupForCondition[CONDITION_COUNT];
    bool blendCandidate[CONDITION_COUNT] = {};
    bool conditionAssigned[CONDITION_COUNT] = {};
    memset(groupForCondition, 0xFF, sizeof(groupForCondition));
    for (uint8_t i = 0; i < PANE_COUNT; i++) conditionAssigned[conditions[i]] = true;

    if (blendConditions && weather.valid) {
      uint8_t first = 0, second = 0;
      if (condition >= 0 && blendPair(condition, first, second)) {
        blendCandidate[first] = true;
        blendCandidate[condition] = true;
        blendCandidate[second] = true;
      } else if (condition >= 0 && condition < FOG) {
        blendCandidate[condition] = true;
      }
      for (uint8_t status = FOG; status < CONDITION_COUNT; status++)
        if (conditionMatches(status, condition, weather)) blendCandidate[status] = true;
    }

    uint8_t groupCount = 0;
    if (blendConditions && weather.valid) {
      for (uint8_t type = 0; type < CONDITION_COUNT; type++) {
        if (blendCandidate[type] && conditionAssigned[type]) groupForCondition[type] = groupCount++;
      }
      if (groupCount < 2) {
        memset(groupForCondition, 0xFF, sizeof(groupForCondition));
        groupCount = 0;
      }
    } else if (!weather.valid && modEnabled) {
      groupCount = groupCountState.load(std::memory_order_relaxed);
    }

    bool changed = false;
    for (uint8_t i = 0; i < PANE_COUNT; i++) {
      uint32_t next = modEnabled ? ACTIVE : 0;
      bool matches = false;
      if (weather.valid) {
        matches = groupCount ? groupForCondition[conditions[i]] != 0xFF :
                               conditionMatches(conditions[i], condition, weather);
      }
      if (matches) {
        next |= VALID | (colors[i] & 0xFFFFFFUL);
        if (groupCount) next |= BLENDED | (uint32_t(groupForCondition[conditions[i]]) << GROUP_SHIFT);
      }
      if (!weather.valid && modEnabled)
        next |= paneState[i].load(std::memory_order_relaxed) & (VALID | BLENDED | GROUP_MASK | 0xFFFFFFUL);
      if (paneState[i].exchange(next, std::memory_order_release) != next) changed = true;
    }
    const uint8_t options = weatherEffect | ((blendSpeed - 1) << 2);
    if (effectState.exchange(options, std::memory_order_release) != options) changed = true;
    if (groupCountState.exchange(groupCount, std::memory_order_release) != groupCount) changed = true;
    if (visualState.exchange(visualBrightness, std::memory_order_release) != visualBrightness) changed = true;
    const uint32_t solid = solidColor & 0xFFFFFFUL;
    if (solidState.exchange(solid, std::memory_order_release) != solid) changed = true;
    ready.store(weather.valid || ready.load(std::memory_order_relaxed), std::memory_order_release);
    if (changed) strip.trigger();
  }

  // report missing setup or weather independently of WLED's currently selected effect.
  const char* status(bool modEnabled) const {
    if (!modEnabled) return "Fluxie off";
    if (effectId == 255) return "Effect unavailable";
    return ready.load(std::memory_order_acquire) ? "Ready" : "Waiting for weather";
  }

  // render every matching pane; solid fills all panes with its own saved color.
  uint16_t render(bool weatherMode, bool demoMode = false) const {
    SEGMENT.fill(BLACK);
    const uint32_t now = millis();
    const uint8_t options = effectState.load(std::memory_order_acquire);
    const bool visual = visualState.load(std::memory_order_acquire);
    const uint8_t effect = options & 0x03;
    const uint8_t groupCount = max(uint8_t(1), groupCountState.load(std::memory_order_acquire));
    // blend adjacent groups and demo panes at the selected speed.
    const uint32_t transitionMs = 800UL + (9 - ((options >> 2) & 0x0F)) * 350UL;
    constexpr uint8_t DEMO_STEPS = 2 * (PANE_COUNT - 1);
    const uint8_t demoPhase = (now / transitionMs) % DEMO_STEPS;
    const uint8_t demoNextPhase = (demoPhase + 1) % DEMO_STEPS;
    const uint8_t demoPane = demoPhase < PANE_COUNT ? demoPhase : DEMO_STEPS - demoPhase;
    const uint8_t demoNext = demoNextPhase < PANE_COUNT ? demoNextPhase : DEMO_STEPS - demoNextPhase;
    const uint8_t demoFade = sin8_t(uint8_t((now % transitionMs) * 128UL / transitionMs - 64));
    const uint32_t position = now % (transitionMs * groupCount);
    const uint8_t currentGroup = position / transitionMs;
    const uint8_t nextGroup = (currentGroup + 1) % groupCount;
    const uint8_t crossfade = sin8_t(uint8_t((position % transitionMs) * 128UL / transitionMs - 64));
    // the first pane in each group supplies the destination for color interpolation.
    uint32_t groupColors[PANE_COUNT] = {};
    bool groupFound[PANE_COUNT] = {};
    if (weatherMode && groupCount > 1) {
      for (uint8_t i = 0; i < PANE_COUNT; i++) {
        const uint32_t sample = paneState[i].load(std::memory_order_acquire);
        if (!(sample & ACTIVE) || !(sample & VALID) || !(sample & BLENDED)) continue;
        const uint8_t group = (sample & GROUP_MASK) >> GROUP_SHIFT;
        if (!groupFound[group]) { groupColors[group] = gamma32(sample & 0xFFFFFFUL); groupFound[group] = true; }
      }
    }
    for (uint8_t paneIndex = 0; paneIndex < PANE_COUNT; paneIndex++) {
      const uint32_t value = paneState[paneIndex].load(std::memory_order_acquire);
      if (!(value & ACTIVE) || (weatherMode && !(value & VALID)) || (demoMode && paneIndex != demoPane && paneIndex != demoNext)) continue;
      const uint8_t row = PANE_COUNT - 1 - paneIndex;
      uint32_t base = demoMode ? SEGMENT.color_wheel(uint8_t(now / 40)) :
                      gamma32(weatherMode ? value & 0xFFFFFFUL : solidState.load(std::memory_order_acquire));
      uint8_t paneLevel = demoMode ? (paneIndex == demoPane ? 255 - demoFade : demoFade) : 255;
      if (weatherMode && (value & BLENDED)) {
        const uint8_t group = (value & GROUP_MASK) >> GROUP_SHIFT;
        paneLevel = group == currentGroup ? 255 - crossfade : group == nextGroup ? crossfade : 0;
        if (group == currentGroup && groupFound[nextGroup]) base = color_blend(base, groupColors[nextGroup], crossfade);
        else if (group == nextGroup && groupFound[currentGroup]) base = color_blend(groupColors[currentGroup], base, crossfade);
      }
      for (uint8_t pixel = 0; pixel < 4; pixel++) {
        uint32_t color = base;
        uint8_t level = paneLevel;
        if (weatherMode && effect == 1) level = uint16_t(level) * (160 + (sin8_t(uint8_t(now / 32)) * 95U / 255)) / 255;
        if (weatherMode && effect == 2) level = uint16_t(level) * (120 + (sin8_t(uint8_t(now / 20 + pixel * 42)) * 135U / 255)) / 255;
        if (weatherMode && effect == 3) color = color_blend(base, rollRainbow(uint8_t(now / 65 + pixel * 32)), 96);
        if (visual) color = normalizeColorLuminance(color);
        if (weatherMode || demoMode) color = color_fade(color, level);
#ifndef WLED_DISABLE_2D
        if (strip.isMatrix && SEGMENT.is2D()) {
          if (Segment::maxWidth == 10 && Segment::maxHeight == 4) SEGMENT.setPixelColorXY(int(row), pixel, color);
          else SEGMENT.setPixelColorXY(pixel, int(row), color);
          continue;
        }
#endif
        SEGMENT.setPixelColor(int(row) * 4 + pixel, color);
      }
    }
    return demoMode || (weatherMode && (effect != 0 || groupCount > 1)) ? 50 : 1000;
  }

private:
  // fixed rainbow matches WLED's default color wheel (wled00/FX.h).
  static uint32_t rollRainbow(uint8_t position) {
    uint8_t pos = 255 - position;
    if (pos < 85) return RGBW32(255 - pos * 3, 0, pos * 3, 0);
    if (pos < 170) {
      pos -= 85;
      return RGBW32(0, pos * 3, 255 - pos * 3, 0);
    }
    pos -= 170;
    return RGBW32(pos * 3, 255 - pos * 3, 0, 0);
  }

  // midpoint WS2812E intensities give a 2:4:1 RGB ratio; actual LEDs may vary.
  // https://datasheet.lcsc.com/datasheet/pdf/68d57a6979e57c1a75683b6ba9f6516b.pdf?productCode=C139127
  static uint32_t normalizeColorLuminance(uint32_t color) {
    const uint8_t r = (color >> 16) & 255, g = (color >> 8) & 255, b = color & 255, w = color >> 24;
    const uint8_t peak = max(max(r, g), max(b, w));
    if (!peak) return color;
    // fluxie is RGB; if a W channel is present, estimate it as full RGB white.
    const uint32_t luminance = 2UL * r + 4UL * g + b + 7UL * w;
    if (luminance <= peak) return color;
    return color_fade(color, uint8_t((uint32_t(peak) * 255UL + luminance / 2) / luminance));
  }

  static constexpr uint32_t VALID = 0x80000000UL;
  static constexpr uint32_t ACTIVE = 0x20000000UL;
  static constexpr uint32_t BLENDED = 0x10000000UL;
  static constexpr uint8_t GROUP_SHIFT = 24;
  static constexpr uint32_t GROUP_MASK = 0x0F000000UL;
  std::atomic<uint8_t> effectState{0};
  std::atomic<uint8_t> groupCountState{0};
  std::atomic<bool> visualState{false};
  std::atomic<uint32_t> paneState[PANE_COUNT]{};
  std::atomic<uint32_t> solidState{0xFFFFFF};
  std::atomic<bool> ready{false};
  uint8_t effectId = 255;
  uint8_t solidEffectId = 255;
  uint8_t demoEffectId = 255;

};

// WLED effects use a function pointer rather than a usermod method.
static uint16_t modeFluxieWeatherPane() {
  if (fluxieWeatherPaneInstance) return fluxieWeatherPaneInstance->render(true);
  SEGMENT.fill(BLACK);
  return 1000;
}

// solid pane uses its own color, independent of other WLED effects.
static uint16_t modeFluxieSolidPane() {
  if (fluxieWeatherPaneInstance) return fluxieWeatherPaneInstance->render(false);
  SEGMENT.fill(BLACK);
  return 1000;
}

// demo fades between neighboring panes while cycling through colors.
static uint16_t modeFluxieDemoPane() {
  if (fluxieWeatherPaneInstance) return fluxieWeatherPaneInstance->render(false, true);
  SEGMENT.fill(BLACK);
  return 1000;
}
