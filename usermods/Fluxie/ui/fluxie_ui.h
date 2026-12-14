#pragma once

#include <Arduino.h>
#include "wled.h"

#include "../hardware/fluxie_config.h"
#include "../hardware/fluxie_display.h"
#include "../hardware/fluxie_input.h"
#include "fluxie_menu.h"
#include "fluxie_animation.h"
#include "../weather/fluxie_weather.h"
#include "../weather/fluxie_weather_pane.h"
#include "../assets/fluxie_icons.h"

enum class FluxieScreen : uint8_t {
  CLOCK,
  CLOCK_SETUP,
  WEATHER_DASHBOARD,
  MENU
};

enum class WeatherSubView : uint8_t {
  OVERVIEW,
  HOURLY_TEMP,
  HOURLY_PRECIP,
  DAILY_LIST
};

class FluxieUI {
public:
  void begin(FluxieDisplay* d, FluxieWeather* w, FluxieWeatherPane* pane);
  void loop();
  void handleInput(FluxieInputEvent event);
  void invalidate();
  void saveSettingsIfIdle();
  void setTimeout(uint32_t ms);
  uint32_t getTimeout() const { return displayTimeoutMs; }
  const char* getLastMenu() const { return FluxieMenu::label(FluxieMenuPage::ROOT, lastRootSelection); }
  void setLastMenu(const char* name) { lastRootSelection = FluxieMenu::rootIndex(name); }
  void setContrast(uint8_t c);
  uint8_t getContrast() const;
  float toDisplayTemp(float celsius) const;
  const char* tempUnitSymbol() const;
  float toDisplayPrecip(float mm) const;
  const char* precipUnitSymbol() const;
  float toDisplayWind(float kmh) const;
  const char* windUnitSymbol() const;

  // shared with the config reader. only user input requests a save.
  bool useFahrenheit = true;
  bool useInches = true;
  bool useMph = true;
  bool use12Hour = false;
  bool visualBrightness = true;
  uint8_t apRestoreBehavior = AP_BEHAVIOR_NO_CONN;
  uint8_t clockDateFormat = 0;
  uint8_t clockFollowHand = 3; // second hand
  uint8_t clockFollowDistance = 65; // percent of the selected hand
  bool clockHandsVisible = true;
  bool clockHandsTapered = true;
  bool clockSeconds = true;
  uint8_t clockHandThickness = 2;
  uint8_t clockDigitBorder = 2;

private:
  FluxieDisplay* display = nullptr;
  FluxieWeather* weather = nullptr;
  FluxieWeatherPane* weatherPane = nullptr;

  // navigation
  FluxieMenu menu;
  uint8_t lastRootSelection = 0;
  FluxieScreen currentScreen = FluxieScreen::CLOCK;
  WeatherSubView weatherView = WeatherSubView::OVERVIEW;

  static constexpr int CLOCK_RADIUS = 115;
  FluxieAnimatedValue screenSlide;
  uint8_t slideFrom[1024] = {};
  bool slidePending = false;
  float slideAngle = 0;
  void startScreenSlide(float angle, uint32_t durationMs);
  void drawScreenSlide();
  FluxieAnimatedValue orbitPosition;
  FluxieAnimatedValue orbitEntry;
  bool returningToClock = false;
  void resetOrbit();
  void drawOrbit();
  static float orbitAngle(float position);
  void drawOrbitIcon(FluxieMenuIcon icon, int x, int y, int badgeRadius);

  FluxieMenuPage animatedMenuPage = FluxieMenuPage::NONE;
  int menuScrollY = 0;
  int menuCursorY = 16;
  bool menuAnimating = false;

  // two small snapshots let weather pages slide without drawing both pages twice.
  uint8_t weatherSlideFrom[1024] = {};
  uint8_t weatherSlideTo[1024] = {};
  int weatherSlideX = 0;
  int weatherSlideDirection = 1;

  uint8_t weatherDailyIndex = 0;
  int forecastScrollX = 0;
  int forecastCursorX = 0;
  bool forecastAnimating = false;

  // redraw and idle timeout
  bool settingsSavePending = false;
  uint32_t settingsChangedMs = 0;
  void requestSettingsSave();

  bool dirty = true;
  uint32_t lastFrameStartMs = 0;
  uint32_t lastActivityMs = 0;
  uint32_t displayTimeoutMs = FLUXIE_DISPLAY_TIMEOUT_MS;
  static constexpr uint8_t TIMEOUT_UNLIMITED_SLOT = 29;
  bool timeoutConfirmPending = false;
  bool timeoutConfirmAccept = false;
  static uint32_t timeoutForSlot(uint8_t slot);
  static uint8_t timeoutSlot(uint32_t timeoutMs);

  FluxieScreen clockSetupReturnScreen = FluxieScreen::CLOCK;
  bool clockSyncRequested = false;
  uint32_t clockSyncStartedMs = 0;
  uint32_t clockSyncMarker = NTP_NEVER;
  uint8_t helpScroll = 0;
  uint8_t connectScroll = 0;
  static constexpr uint8_t CONNECT_LINE_COUNT = 9;
  uint8_t editingTimezone = 0;

  bool factoryResetConfirmed = false;
  bool networkResetConfirmed = false;
  bool rebootConfirmed = false;
  bool noticeActive = false;
  char noticeLine1[24] = {0};
  char noticeLine2[24] = {0};

  uint8_t contrastValue = FLUXIE_DEFAULT_CONTRAST;
  uint32_t editingColor = 0;
  uint8_t colorDigitIndex = 0;
  uint8_t editingCondition = 0;
  uint8_t editingPattern = 0;

  char editingZip[6] = "10001";
  uint8_t zipDigitIndex = 0;

  void switchToWeatherDashboard();
  void changeWeatherView(WeatherSubView view, int direction);
  void drawWeatherTransition();
  static int approach(int current, int target);
  void handleWeatherDashboardInput(FluxieInputEvent event);
  void handleMenuInput(FluxieInputEvent event);
  static bool isPress(FluxieInputEvent event);
  static int turnDirection(FluxieInputEvent event);
  void handleLeafInput(FluxieMenuPage page, FluxieInputEvent event);
  void togglePower();
  void syncNetworkTime();
  struct TimezoneOption { int16_t minutes; const char* name; };
  static const TimezoneOption* timezoneOptions(uint8_t& count);
  void setTimezone(int minutes);
  static const char* const* helpLines(FluxieMenuPage page, uint8_t& count);
  static int timezoneOffsetMinutes();
  void updateClockSetup();
  void executeFactoryReset();
  void executeNetworkReset();
  bool verifyNetworkReset();
  void toggleForceAP();
  void adjustBrightness(int delta);
  uint8_t visualBrightnessPercent() const;
  void adjustScreenBrightness(int delta);
  void adjustDisplayTimeout(int direction);
  void showNotice(const char* line1, const char* line2);
  void render();
  void drawNotice();
  void drawClock();
  void clockCenter(float& x, float& y) const;
  void drawClockFace(int centerX, int centerY, int textCenterX, int textCenterY);
  void drawClockText(const char* text, int x, int baseline, const uint8_t* font, uint8_t spacing = 0);
  void drawClockLine(int x0, int y0, int x1, int y1);
  void drawClockHand(int x, int y, float angle, int length, int halfWidth);
  void drawClockSetup();
  void drawWeatherDashboard();
  void drawHeader(const char* title);
  void drawWeatherHeader(const char* title);
  const uint8_t* getWeatherIcon(uint16_t code);
  void drawScroll(int16_t x, int16_t y, int16_t maxW, const char* str);
  void drawWeatherOverview();
  void drawTemperatureGraph();
  void drawPrecipitationGraph();
  void drawForecast();
  void drawWeatherError();
  void drawMenu();
  void drawControlPage(FluxieMenuPage page);
  void drawChoiceList(FluxieMenuPage page);
  void drawHelp(FluxieMenuPage page);
  void saveColorEdit(FluxieMenuPage page);
  void drawNetworkInfo();
  void drawFactoryReset();
  static const char* menuPageTitle(FluxieMenuPage page);
  const char* menuItemLabel(FluxieMenuPage page, uint8_t row) const;
};

// display and weather are owned by the usermod and outlive this UI.
void FluxieUI::begin(FluxieDisplay* d, FluxieWeather* w, FluxieWeatherPane* pane) {
  display = d;
  weather = w;
  weatherPane = pane;
  menu.begin(lastRootSelection);
  currentScreen = toki.getTimeSource() == TOKI_TS_NONE ? FluxieScreen::CLOCK_SETUP : FluxieScreen::CLOCK;
  weatherView = WeatherSubView::OVERVIEW;
  lastActivityMs = millis();
  dirty = true;
}

// idle screens go home, then sleep. menus redraw faster for scrolling text.
void FluxieUI::loop() {
  if (currentScreen == FluxieScreen::CLOCK_SETUP) updateClockSetup();
  const uint32_t now = millis();

  if (displayTimeoutMs > 0 && now - lastActivityMs >= displayTimeoutMs) display->sleep();

  if (currentScreen != FluxieScreen::CLOCK && currentScreen != FluxieScreen::CLOCK_SETUP && now - lastActivityMs >= 45000) {
    currentScreen = FluxieScreen::CLOCK;
    weatherView = WeatherSubView::OVERVIEW;
    menu.begin(lastRootSelection);
    dirty = true;
  }

  // cap OLED traffic so animation leaves time for input and the main loop.
  const uint32_t elapsed = now - lastFrameStartMs;
  const bool movingForecast = currentScreen == FluxieScreen::WEATHER_DASHBOARD &&
                              weatherView == WeatherSubView::DAILY_LIST && forecastAnimating;
  const bool movingMenu = currentScreen == FluxieScreen::MENU &&
                          (menuAnimating || (menu.page() == FluxieMenuPage::ROOT &&
                           (orbitPosition.active(now) || orbitEntry.active(now))));
  const bool movingWeather = currentScreen == FluxieScreen::WEATHER_DASHBOARD && weatherSlideX != 0;
  const bool movingSlide = slidePending || screenSlide.active(now) || returningToClock;
  constexpr uint32_t FRAME_INTERVAL_MS = 33; // target about 30 fps, measured start-to-start
  const uint32_t refreshMs = display->scrolling() || movingForecast || movingMenu || movingWeather || movingSlide ? FRAME_INTERVAL_MS :
                             currentScreen == FluxieScreen::CLOCK_SETUP ? 200 : 1000;
  if (!display->sleeping() && elapsed >= FRAME_INTERVAL_MS && (dirty || elapsed >= refreshMs)) {
    lastFrameStartMs = now;
    render();
    dirty = false;
  }
}

void FluxieUI::invalidate() {
  dirty = true;
}

void FluxieUI::setTimeout(uint32_t ms) {
  displayTimeoutMs = ms;
}

void FluxieUI::setContrast(uint8_t c) {
  contrastValue = c;
  if (display) display->setContrast(c);
}

uint8_t FluxieUI::getContrast() const {
  return contrastValue;
}

#include "fluxie_ui_input.h"
#include "fluxie_ui_actions.h"
#include "fluxie_ui_render.h"
#include "fluxie_ui_motion.h"
#include "fluxie_ui_weather.h"
