#pragma once

#include <stdint.h>
#include <string.h>

enum class FluxieMenuPage : uint8_t {
  ROOT,
  LEDS,
  LEDS_BRIGHTNESS,
  LEDS_COLOR,
  LEDS_MODE,
  LEDS_SOLID,
  LEDS_WEATHER,
  LEDS_WEATHER_SPEED,
  PANE_SETTINGS,
  PANE_WEATHER,
  PANE_COLOR,
  EXTRAS,
  EXTRA_PATTERN,
  PANES,
  CLOCK_SETTINGS,
  DISPLAY_SETTINGS,
  SETTINGS,
  SETTINGS_TIMEZONE,
  SETTINGS_SCREEN_BRI,
  SETTINGS_SLEEP,
  SETTINGS_CLOCK_HANDS,
  SETTINGS_FOLLOW_DISTANCE,
  SETTINGS_UNITS,
  SETTINGS_ZIP,
  SETTINGS_WIFI_INFO,
  CONNECT,
  SETTINGS_FACTORY_RESET,
  SETTINGS_NETWORK_RESET,
  SETTINGS_REBOOT,
  HELP,
  HELP_CONTROLS,
  HELP_WEATHER,
  HELP_LIGHT,
  HELP_PANES,
  HELP_CLOCK,
  HELP_DISPLAY,
  HELP_SETTINGS,
  HELP_SETUP,
  HELP_CONNECT,
  NONE
};

enum class FluxieMenuIcon : uint8_t { None, Weather, Light, Settings, Help, Panes, Clock, Display, Extras, Connect };

struct FluxieMenuItem {
  const char* label;
  FluxieMenuPage child;
  FluxieMenuIcon icon;
  constexpr FluxieMenuItem(const char* text, FluxieMenuPage page, FluxieMenuIcon symbol = FluxieMenuIcon::None)
    : label(text), child(page), icon(symbol) {}
};

class FluxieMenu {
public:
  void begin(uint8_t rootSelection = 0) {
    depth = 1;
    stack[0] = {FluxieMenuPage::ROOT, rootSelection < rootItemCount() ? rootSelection : uint8_t(0)};
  }
  FluxieMenuPage page() const { return stack[depth - 1].page; }
  uint8_t selection() const { return stack[depth - 1].row; }
  uint8_t level() const { return depth; }

  uint8_t itemCount() const {
    uint8_t count;
    items(page(), count);
    return count;
  }

  static uint8_t rootItemCount() {
    uint8_t count;
    items(FluxieMenuPage::ROOT, count);
    return count;
  }

  // persist the label rather than the row, so reordering nodes keeps the selection.
  static uint8_t rootIndex(const char* name) {
    if (!name) return 0;
    uint8_t count;
    const FluxieMenuItem* list = items(FluxieMenuPage::ROOT, count);
    for (uint8_t i = 0; i < count; i++) {
      if (strncmp(name, list[i].label, 32) == 0) return i;
    }
    return 0;
  }

  static FluxieMenuIcon rootIcon(uint8_t row) {
    uint8_t count;
    const FluxieMenuItem* list = items(FluxieMenuPage::ROOT, count);
    return row < count ? list[row].icon : FluxieMenuIcon::None;
  }

  // space root destinations uniformly, starting with Light at the top.
  static float rootAngle(uint8_t row) {
    const uint8_t count = rootItemCount();
    return count && row < count ? -1.5707963f + 6.2831853f * row / count : 0;
  }

  static bool isLeafPage(FluxieMenuPage page) {
    uint8_t count;
    items(page, count);
    return count == 0;
  }

  // keep the parent row so back lands where we came from.
  void select() {
    uint8_t count;
    const FluxieMenuItem* list = items(page(), count);
    if (selection() >= count || depth >= sizeof(stack) / sizeof(stack[0])) return;
    const FluxieMenuPage child = list[selection()].child;
    if (child != FluxieMenuPage::NONE) stack[depth++] = {child, 0};
  }

  bool back() {
    if (depth == 1) return false;
    depth--;
    return true;
  }

  void move(int direction) {
    const uint8_t count = itemCount();
    if (count == 0) return;
    stack[depth - 1].row = (selection() + count + direction) % count;
  }

  static const char* label(FluxieMenuPage page, uint8_t row) {
    uint8_t count;
    const FluxieMenuItem* list = items(page, count);
    return row < count ? list[row].label : "";
  }

private:
  struct Frame { FluxieMenuPage page; uint8_t row; };
  Frame stack[5] = {};
  uint8_t depth = 1;

  // labels and destinations live together. units toggle in place, weather opens outside the menu.
  static const FluxieMenuItem* items(FluxieMenuPage page, uint8_t& count) {
    static const FluxieMenuItem root[] = {
      {"Light", FluxieMenuPage::LEDS, FluxieMenuIcon::Light},
      {"Weather", FluxieMenuPage::NONE, FluxieMenuIcon::Weather},
      {"Panes", FluxieMenuPage::PANES, FluxieMenuIcon::Panes},
      {"Settings", FluxieMenuPage::SETTINGS, FluxieMenuIcon::Settings},
      {"Display", FluxieMenuPage::DISPLAY_SETTINGS, FluxieMenuIcon::Display},
      {"Clock", FluxieMenuPage::CLOCK_SETTINGS, FluxieMenuIcon::Clock},
      {"Help", FluxieMenuPage::HELP, FluxieMenuIcon::Help},
      {"Extras", FluxieMenuPage::EXTRAS, FluxieMenuIcon::Extras},
      {"Connect", FluxieMenuPage::CONNECT, FluxieMenuIcon::Connect}
    };
    static const FluxieMenuItem leds[] = {
      {"Mode", FluxieMenuPage::LEDS_MODE}, {"Brightness", FluxieMenuPage::LEDS_BRIGHTNESS}
    };
    static const FluxieMenuItem panes[] = {
      {"Pane 1 (front)", FluxieMenuPage::PANE_SETTINGS}, {"Pane 2", FluxieMenuPage::PANE_SETTINGS},
      {"Pane 3", FluxieMenuPage::PANE_SETTINGS}, {"Pane 4", FluxieMenuPage::PANE_SETTINGS},
      {"Pane 5", FluxieMenuPage::PANE_SETTINGS}, {"Pane 6", FluxieMenuPage::PANE_SETTINGS},
      {"Pane 7", FluxieMenuPage::PANE_SETTINGS}, {"Pane 8", FluxieMenuPage::PANE_SETTINGS},
      {"Pane 9", FluxieMenuPage::PANE_SETTINGS}, {"Pane 10 (back)", FluxieMenuPage::PANE_SETTINGS}
    };
    static const FluxieMenuItem paneSettings[] = {
      {"Weather", FluxieMenuPage::PANE_WEATHER}, {"Color", FluxieMenuPage::PANE_COLOR}
    };
    static const FluxieMenuItem modes[] = {
      {"Solid", FluxieMenuPage::LEDS_SOLID}, {"Weather", FluxieMenuPage::LEDS_WEATHER},
      {"Demo", FluxieMenuPage::NONE}
    };
    static const FluxieMenuItem solid[] = {
      {"Use solid", FluxieMenuPage::NONE}, {"Color", FluxieMenuPage::LEDS_COLOR}
    };
    static const FluxieMenuItem weather[] = {
      {"Use weather", FluxieMenuPage::NONE}, {"Blend conditions", FluxieMenuPage::NONE},
      {"Effect", FluxieMenuPage::NONE}, {"Blend speed", FluxieMenuPage::LEDS_WEATHER_SPEED}
    };
    static const FluxieMenuItem extras[] = {
      {"WLED pattern", FluxieMenuPage::EXTRA_PATTERN}, {"Keep setup AP on", FluxieMenuPage::NONE}
    };
    static const FluxieMenuItem clockSettings[] = {
      {"Time format", FluxieMenuPage::NONE},
      {"Date format", FluxieMenuPage::NONE},
      {"Timezone", FluxieMenuPage::SETTINGS_TIMEZONE},
      {"Sync clock", FluxieMenuPage::NONE},
      {"Clock hands", FluxieMenuPage::SETTINGS_CLOCK_HANDS},
      {"Clock view", FluxieMenuPage::NONE},
      {"Follow distance", FluxieMenuPage::SETTINGS_FOLLOW_DISTANCE}
    };
    static const FluxieMenuItem displaySettings[] = {
      {"Contrast", FluxieMenuPage::SETTINGS_SCREEN_BRI},
      {"Timeout", FluxieMenuPage::SETTINGS_SLEEP},
      {"Border", FluxieMenuPage::NONE}
    };
    static const FluxieMenuItem settings[] = {
      {"Units", FluxieMenuPage::SETTINGS_UNITS},
      {"Weather ZIP code", FluxieMenuPage::SETTINGS_ZIP},
      {"Wi-Fi / web setup", FluxieMenuPage::SETTINGS_WIFI_INFO},
      {"Reboot", FluxieMenuPage::SETTINGS_REBOOT},
      {"Network reset", FluxieMenuPage::SETTINGS_NETWORK_RESET},
      {"Factory reset", FluxieMenuPage::SETTINGS_FACTORY_RESET}
    };
    static const FluxieMenuItem units[] = {
      {"Temperature", FluxieMenuPage::NONE}, {"Rain", FluxieMenuPage::NONE},
      {"Wind", FluxieMenuPage::NONE}
    };
    static const FluxieMenuItem hands[] = {
      {"Hands", FluxieMenuPage::NONE}, {"Style", FluxieMenuPage::NONE},
      {"Thickness", FluxieMenuPage::NONE}, {"Seconds", FluxieMenuPage::NONE}
    };
    static const FluxieMenuItem help[] = {
      {"Controls", FluxieMenuPage::HELP_CONTROLS},
      {"Weather", FluxieMenuPage::HELP_WEATHER},
      {"Light", FluxieMenuPage::HELP_LIGHT},
      {"Panes", FluxieMenuPage::HELP_PANES},
      {"Clock", FluxieMenuPage::HELP_CLOCK},
      {"Display", FluxieMenuPage::HELP_DISPLAY},
      {"Settings", FluxieMenuPage::HELP_SETTINGS},
      {"Setup", FluxieMenuPage::HELP_SETUP},
      {"Connect", FluxieMenuPage::HELP_CONNECT}
    };
    switch (page) {
      case FluxieMenuPage::ROOT: count = sizeof(root) / sizeof(root[0]); return root;
      case FluxieMenuPage::LEDS: count = sizeof(leds) / sizeof(leds[0]); return leds;
      case FluxieMenuPage::PANES: count = sizeof(panes) / sizeof(panes[0]); return panes;
      case FluxieMenuPage::PANE_SETTINGS: count = sizeof(paneSettings) / sizeof(paneSettings[0]); return paneSettings;
      case FluxieMenuPage::LEDS_WEATHER: count = sizeof(weather) / sizeof(weather[0]); return weather;
      case FluxieMenuPage::LEDS_SOLID: count = sizeof(solid) / sizeof(solid[0]); return solid;
      case FluxieMenuPage::EXTRAS: count = sizeof(extras) / sizeof(extras[0]); return extras;
      case FluxieMenuPage::LEDS_MODE: count = sizeof(modes) / sizeof(modes[0]); return modes;
      case FluxieMenuPage::DISPLAY_SETTINGS: count = sizeof(displaySettings) / sizeof(displaySettings[0]); return displaySettings;
      case FluxieMenuPage::CLOCK_SETTINGS: count = sizeof(clockSettings) / sizeof(clockSettings[0]); return clockSettings;
      case FluxieMenuPage::SETTINGS: count = sizeof(settings) / sizeof(settings[0]); return settings;
      case FluxieMenuPage::SETTINGS_CLOCK_HANDS: count = sizeof(hands) / sizeof(hands[0]); return hands;
      case FluxieMenuPage::SETTINGS_UNITS: count = sizeof(units) / sizeof(units[0]); return units;
      case FluxieMenuPage::HELP: count = sizeof(help) / sizeof(help[0]); return help;
      default: count = 0; return nullptr;
    }
  }
};
