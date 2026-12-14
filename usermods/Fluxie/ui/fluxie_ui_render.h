#pragma once

// one frame, one normal font. the clock and ZIP editor use larger digits.
void FluxieUI::render() {
  if (!display) return;
  display->clear();
  display->gfx().setFont(u8g2_font_6x10_tf);

  if (currentScreen == FluxieScreen::CLOCK) {
    if (returningToClock && orbitEntry.active(millis())) drawOrbit();
    else {
      returningToClock = false;
      drawClock();
    }
  } else if (currentScreen == FluxieScreen::CLOCK_SETUP) {
    drawClockSetup();
  } else if (currentScreen == FluxieScreen::WEATHER_DASHBOARD) {
    drawWeatherDashboard();
    if (weatherSlideX != 0) drawWeatherTransition();
  } else if (currentScreen == FluxieScreen::MENU) {
    drawMenu();
  }

  if (noticeActive) {
    drawNotice();
  }

  if (slidePending) drawScreenSlide();
  display->send();
}

// notice box: two short status lines.
void FluxieUI::drawNotice() {
  display->gfx().setDrawColor(0);
  display->gfx().drawBox(4, 8, 120, 48);
  display->gfx().setDrawColor(1);
  display->gfx().drawFrame(4, 8, 120, 48);
  display->gfx().drawFrame(6, 10, 116, 44);

  drawScroll(12, 24, 104, noticeLine1);
  drawScroll(12, 38, 104, noticeLine2);

}

// the home clock shares its face with the center of the menu wheel.
void FluxieUI::drawClock() {
  if (toki.getTimeSource() == TOKI_TS_NONE) {
    display->gfx().drawStr(4, 30, "Clock not set");
    display->gfx().drawStr(4, 44, WiFi.status() == WL_CONNECTED ? "Ready to sync" : "Wi-Fi disconnected");
    return;
  }
  float centerX, centerY;
  clockCenter(centerX, centerY);
  drawClockFace(int(centerX), int(centerY), 64, 32);
  char buf[24];
  if (clockDateFormat == 1)
    snprintf(buf, sizeof(buf), "%02d/%02d", month(localTime), day(localTime));
  else
    snprintf(buf, sizeof(buf), "%s. %u", monthShortStr(month(localTime)), unsigned(day(localTime)));
  drawClockText(buf, 2, 58, u8g2_font_6x10_tf, 1);
  if (weather->get().valid) {
    snprintf(buf, sizeof(buf), "%.1f%s", toDisplayTemp(weather->get().temperature), tempUnitSymbol());
    const int width = display->gfx().getStrWidth(buf) + strlen(buf) - 1;
    drawClockText(buf, 126 - width, 58, u8g2_font_6x10_tf, 1);
  }
  if (use12Hour) drawClockText(hour(localTime) < 12 ? "am" : "pm", 112, 12, u8g2_font_6x10_tf);
}

// track a chosen point on the selected hand while keeping the clock unrotated.
void FluxieUI::clockCenter(float& x, float& y) const {
  x = 64.0f;
  y = 32.0f;
  if (!clockFollowHand || toki.getTimeSource() == TOKI_TS_NONE) return;
  constexpr float tau = 6.2831853f;
  float angle;
  float distance;
  if (clockFollowHand == 1) {
    angle = (hour(localTime) % 12 + minute(localTime) / 60.0f) * (tau / 12.0f);
    distance = 60.0f; // hour hand length
  } else if (clockFollowHand == 2) {
    angle = minute(localTime) * (tau / 60.0f);
    distance = 90.0f; // minute hand length
  } else {
    angle = second(localTime) * (tau / 60.0f);
    distance = 100.0f; // second hand length
  }
  distance *= clockFollowDistance / 100.0f;
  x -= distance * sinf(angle);
  y += distance * cosf(angle);
}

// clip clock strokes before drawing: the wheel center can be outside the viewport.
void FluxieUI::drawClockLine(int x0, int y0, int x1, int y1) {
  const int dx = x1 - x0, dy = y1 - y0;
  const int steps = max(abs(dx), abs(dy));
  for (int i = 0; i <= steps; i++) {
    const int x = steps ? x0 + dx * i / steps : x0;
    const int y = steps ? y0 + dy * i / steps : y0;
    if (x >= 0 && x < 128 && y >= 0 && y < 64) display->gfx().drawPixel(x, y);
  }
}

// draw a tapered hand and a short counterweight around the clock's pivot.
void FluxieUI::drawClockHand(int x, int y, float angle, int length, int halfWidth) {
  const float dx = sinf(angle), dy = -cosf(angle);
  const int tipX = x + int(length * dx), tipY = y + int(length * dy);
  for (int offset = -halfWidth; offset <= halfWidth; offset++) {
    const int baseX = x + int(offset * -dy), baseY = y + int(offset * dx);
    const int endX = clockHandsTapered ? tipX : tipX + int(offset * -dy);
    const int endY = clockHandsTapered ? tipY : tipY + int(offset * dx);
    drawClockLine(baseX, baseY, endX, endY);
    drawClockLine(baseX, baseY, x - int(7 * dx), y - int(7 * dy));
  }
}

// draw the same live face on the home screen and in the menu's world coordinates.
void FluxieUI::drawClockFace(int centerX, int centerY, int textCenterX, int textCenterY) {
  U8G2& g = display->gfx();
  constexpr float tau = 6.2831853f;
  constexpr int radius = CLOCK_RADIUS;
  // join samples so the enlarged rim stays continuous when cropped by the display.
  int previousX = centerX + radius, previousY = centerY;
  int previousInnerX = centerX + radius - 1, previousInnerY = centerY;
  for (int degree = 2; degree <= 360; degree += 2) {
    const float angle = degree * (tau / 360.0f);
    const float cs = cosf(angle), sn = sinf(angle);
    const int x = centerX + int(radius * cs), y = centerY + int(radius * sn);
    const int innerX = centerX + int((radius - 1) * cs), innerY = centerY + int((radius - 1) * sn);
    drawClockLine(previousX, previousY, x, y);
    drawClockLine(previousInnerX, previousInnerY, innerX, innerY);
    previousX = x; previousY = y;
    previousInnerX = innerX; previousInnerY = innerY;
  }
  for (int mark = 0; mark < 12; mark++) {
    const float angle = mark * (tau / 12.0f);
    drawClockLine(centerX + int((radius - 7) * sinf(angle)), centerY - int((radius - 7) * cosf(angle)),
                  centerX + int((radius - 1) * sinf(angle)), centerY - int((radius - 1) * cosf(angle)));
  }
  if (toki.getTimeSource() == TOKI_TS_NONE) return;
  if (clockHandsVisible) {
    const float minuteAngle = minute(localTime) * (tau / 60.0f);
    const float hourAngle = (hour(localTime) % 12 + minute(localTime) / 60.0f) * (tau / 12.0f);
    drawClockHand(centerX, centerY, minuteAngle, 90, clockHandThickness);
    drawClockHand(centerX, centerY, hourAngle, 60, clockHandThickness + 2);
    if (clockSeconds) {
      const float angle = second(localTime) * (tau / 60.0f);
      drawClockLine(centerX - int(12 * sinf(angle)), centerY + int(12 * cosf(angle)),
                    centerX + int(100 * sinf(angle)), centerY - int(100 * cosf(angle)));
    }
    if (centerX >= 3 && centerX < 125 && centerY >= 3 && centerY < 61) {
      g.setDrawColor(0);
      g.drawDisc(centerX, centerY, 3);
      g.setDrawColor(1);
      g.drawCircle(centerX, centerY, 3);
      g.drawPixel(centerX, centerY);
    }
  }

  uint8_t h = hour(localTime);
  if (use12Hour) { h %= 12; if (h == 0) h = 12; }
  char timeText[6];
  snprintf(timeText, sizeof(timeText), "%02u:%02u", h, minute(localTime));
  g.setFont(u8g2_font_logisoso32_tn);
  const int x = textCenterX - g.getStrWidth(timeText) / 2;
  drawClockText(timeText, x, textCenterY + 8, u8g2_font_logisoso32_tn);
}

// apply the same adjustable halo to the clock digits and supporting text.
void FluxieUI::drawClockText(const char* text, int x, int baseline, const uint8_t* font, uint8_t spacing) {
  U8G2& g = display->gfx();
  uint8_t* frame = g.getBufferPtr();
  memcpy(weatherSlideTo, frame, sizeof(weatherSlideTo));
  g.clearBuffer();
  g.setFont(font);
  g.setFontMode(1);
  g.setDrawColor(1);
  for (const char* c = text; *c; c++) {
    const char glyph[] = {*c, '\0'};
    if (x >= 0 && x < 128 && baseline >= 0 && baseline < 96)
      g.drawGlyph(x, baseline, *c);
    x += g.getStrWidth(glyph) + spacing;
  }
  memcpy(weatherSlideFrom, frame, sizeof(weatherSlideFrom));
  for (int page = 0; page < 8; page++) {
    for (int column = 0; column < 128; column++) {
      const int index = page * 128 + column;
      uint8_t row = 0, above = 0, below = 0;
      // dilate the mask across neighboring columns and OLED pages.
      for (int offset = -int(clockDigitBorder); offset <= int(clockDigitBorder); offset++) {
        const int nx = column + offset;
        if (nx < 0 || nx >= 128) continue;
        row |= weatherSlideFrom[page * 128 + nx];
        if (page > 0) above |= weatherSlideFrom[(page - 1) * 128 + nx];
        if (page < 7) below |= weatherSlideFrom[(page + 1) * 128 + nx];
      }
      uint8_t halo = row;
      for (int shift = 1; shift <= clockDigitBorder; shift++) {
        halo |= (row << shift) | (row >> shift) | (above >> (8 - shift)) | (below << (8 - shift));
      }
      const uint8_t glyph = weatherSlideFrom[index];
      frame[index] = (weatherSlideTo[index] & ~halo) | glyph;
    }
  }
  g.setDrawColor(1);
  g.setFontMode(0);
  g.setFont(u8g2_font_6x10_tf);
}

// show actual startup milestones as a compact console, with a blinking wait marker.
void FluxieUI::drawClockSetup() {
  U8G2& g = display->gfx();
  const bool connected = WiFi.status() == WL_CONNECTED;
  const char* waiting = (millis() / 500) % 2 ? "_" : "";
  char line[64];
  drawHeader("Starting Fluxie");
  if (!connected && apActive) {
    g.drawStr(0, 22, "> Wi-Fi setup needed");
    snprintf(line, sizeof(line), "> Join: %s", apSSID[0] ? apSSID : "WLED-AP");
    drawScroll(0, 32, 126, line);
    snprintf(line, sizeof(line), "> Pass: %s", DEFAULT_AP_PASS);
    drawScroll(0, 42, 126, line);
    snprintf(line, sizeof(line), "> Open: %s", WiFi.softAPIP().toString().c_str());
    drawScroll(0, 52, 126, line);
    g.drawStr(0, 63, "Back: skip");
  } else if (!connected) {
    g.drawStr(0, 24, "> Display ready");
    snprintf(line, sizeof(line), "> Connecting Wi-Fi%s", waiting);
    g.drawStr(0, 36, line);
    g.drawStr(0, 48, "> Waiting for network");
    g.drawStr(0, 60, "Back: skip");
  } else {
    // as the connection completes, move the previous line upward like a console log.
    const uint32_t elapsed = millis() - clockSyncStartedMs;
    const int shift = clockSyncRequested && elapsed < 600 ? int(elapsed / 50) : 12;
    if (shift <= 2) g.drawStr(0, 24 - shift, "> Display ready");
    g.drawStr(0, 36 - shift, "> Wi-Fi connected");
    if (!ntpConnected || (clockSyncRequested && elapsed >= 15000)) {
      g.drawStr(0, 48 - shift, "> Clock sync delayed");
      if (shift == 12) g.drawStr(0, 48, "> Check internet");
      g.drawStr(0, 60, "Confirm: retry");
    } else {
      snprintf(line, sizeof(line), "> %s%s", ntpPacketSentTime == NTP_NEVER ? "Sending NTP" : "Awaiting NTP reply", waiting);
      g.drawStr(0, 48 - shift, line);
      snprintf(line, sizeof(line), "> IP: %s", WiFi.localIP().toString().c_str());
      if (shift == 12) drawScroll(0, 48, 126, line);
      g.drawStr(0, 60, "Back: skip");
    }
  }
}

// same title, back arrow, and divider on every page.
void FluxieUI::drawHeader(const char* title) {
  drawScroll(0, 8, 104, title);
  display->gfx().drawStr(112, 8, "<-");
  display->gfx().drawHLine(0, 11, 128);
}

// long labels slide inside their own row.
void FluxieUI::drawScroll(int16_t x, int16_t y, int16_t maxW, const char* str) {
  if (!display || !str) return;
  display->drawScrollingStr(x, y, maxW, str, millis());
}

// menu: the list and rectangular cursor ease vertically. only the selected label scrolls.
void FluxieUI::drawMenu() {
  const FluxieMenuPage page = menu.page();
  const bool paneWeather = page == FluxieMenuPage::PANE_WEATHER;
  const uint8_t row = paneWeather ? editingCondition : menu.selection();
  const uint8_t count = paneWeather ? FluxieWeatherPane::CONDITION_COUNT : menu.itemCount();
  if (page >= FluxieMenuPage::HELP_CONTROLS && page <= FluxieMenuPage::HELP_CONNECT) {
    animatedMenuPage = FluxieMenuPage::NONE;
    menuAnimating = false;
    drawHelp(page);
    return;
  }
  if (page == FluxieMenuPage::SETTINGS_TIMEZONE) {
    animatedMenuPage = FluxieMenuPage::NONE;
    menuAnimating = false;
    drawChoiceList(page);
    return;
  }
  if (page == FluxieMenuPage::EXTRA_PATTERN) {
    animatedMenuPage = FluxieMenuPage::NONE;
    menuAnimating = false;
    drawChoiceList(page);
    return;
  }
  if (FluxieMenu::isLeafPage(page) && !paneWeather) {
    animatedMenuPage = FluxieMenuPage::NONE;
    menuAnimating = false;
    drawControlPage(page);
    return;
  }

  if (page == FluxieMenuPage::ROOT) {
    menuAnimating = orbitPosition.active(millis()) || orbitEntry.active(millis());
    animatedMenuPage = FluxieMenuPage::NONE;
    drawOrbit();
    return;
  }

  drawHeader(paneWeather ? "Pane weather" : menuPageTitle(page));
  const int targetScroll = row >= 3 ? (row - 2) * 14 : 0;
  const int targetCursor = 16 + row * 14 - targetScroll;
  if (animatedMenuPage != page) {
    animatedMenuPage = page;
    menuScrollY = targetScroll;
    menuCursorY = targetCursor;
  }
  menuScrollY = approach(menuScrollY, targetScroll);
  menuCursorY = approach(menuCursorY, targetCursor);
  menuAnimating = menuScrollY != targetScroll || menuCursorY != targetCursor;

  for (uint8_t i = 0; i < count; i++) {
    const int y = 26 + i * 14 - menuScrollY;
    if (y < 14 || y - 10 >= 62) continue;
    const char* label = paneWeather ? FluxieWeatherPane::conditionName(i) : menuItemLabel(page, i);
    if (i == row) {
      display->drawScrollingStr(8, y, 104, label, millis(), 14, 62);
    } else {
      display->gfx().setClipWindow(8, 14, 112, 62);
      display->gfx().drawStr(8, y, label);
      display->gfx().setMaxClipWindow();
    }
    if (paneWeather && weatherPane && i == weatherPane->conditions[weatherPane->pane]) {
      display->gfx().setClipWindow(112, 14, 122, 62);
      display->gfx().drawStr(115, y, "*");
      display->gfx().setMaxClipWindow();
    }
  }
  display->gfx().drawFrame(2, menuCursorY, 116, 12);
  if (targetScroll > 0) display->gfx().drawGlyph(122, 22, '^');
  if (targetScroll / 14 + 3 < count) display->gfx().drawGlyph(122, 54, 'v');
}

// draw neighboring choices around the highlighted timezone or WLED effect.
void FluxieUI::drawChoiceList(FluxieMenuPage page) {
  const bool patterns = page == FluxieMenuPage::EXTRA_PATTERN;
  const bool timezone = page == FluxieMenuPage::SETTINGS_TIMEZONE;
  uint8_t zoneCount = 0;
  const TimezoneOption* zones = timezoneOptions(zoneCount);
  const int count = patterns ? strip.getModeCount() : zoneCount;
  drawHeader(patterns ? "WLED pattern" : "Timezone");
  if (patterns) display->gfx().drawStr(85, 8, "Use");
  if (!count) return;
  const int selected = patterns ? editingPattern : editingTimezone;
  auto adjacent = [patterns, timezone, count](int choice, int direction) {
    if (timezone) return constrain(choice + direction, 0, count - 1);
    for (int tries = 0; tries < count; tries++) {
      choice = (choice + count + direction) % count;
      if (!patterns || strncmp_P("RSVD", strip.getModeData(choice), 4) != 0) break;
    }
    return choice;
  };
  const int rows[] = {adjacent(selected, -1), selected, adjacent(selected, 1)};
  U8G2& g = display->gfx();
  for (uint8_t row = 0; row < 3; row++) {
    char label[48];
    if (patterns) {
      strncpy_P(label, strip.getModeData(rows[row]), sizeof(label) - 1);
      label[sizeof(label) - 1] = 0;
      char* separator = strchr(label, '@');
      if (separator) *separator = 0;
    } else {
      const int minutes = zones[rows[row]].minutes;
      const int magnitude = abs(minutes);
      snprintf(label, sizeof(label), "%s %c%02d:%02d", zones[rows[row]].name, minutes < 0 ? '-' : '+', magnitude / 60, magnitude % 60);
    }
    if (timezone && row != 1 && rows[row] == selected) continue;
    const int y = 24 + row * 15;
    if (row == 1) display->drawScrollingStr(8, y, 104, label, millis(), 14, 62);
    else {
      g.setClipWindow(8, 14, 112, 62);
      g.drawStr(8, y, label);
      g.setMaxClipWindow();
    }
    const bool active = patterns ? rows[row] == strip.getMainSegment().mode :
                        zones[rows[row]].minutes == timezoneOffsetMinutes();
    if (active) g.drawStr(115, y, "*");
  }
  g.drawFrame(2, 29, 124, 12);
}

// short wrapped lines keep the help readable on the small OLED.
const char* const* FluxieUI::helpLines(FluxieMenuPage page, uint8_t& count) {
  static const char* const controls[] = {"Turn the dial to", "browse and edit.", "Press to select.", "Press Back to return.", "On the clock, Back", "toggles the light.", "The first input wakes", "a sleeping display."};
  static const char* const weatherHelp[] = {"Turn to browse the", "current conditions,", "hourly graphs and", "seven-day forecast.", "Press to refresh.", "Back returns to the", "previous screen."};
  static const char* const light[] = {"Choose Solid, Weather", "or Demo under Mode.", "Solid has its own", "editable RGB color.", "In Brightness, press", "to toggle Standard", "and Visual steps.", "Back returns. Extras", "has WLED patterns."};
  static const char* const panes[] = {"Choose a pane to set", "its weather and RGB.", "Pane 1 is the front;", "pane 10 is the back.", "Matching panes light", "in Weather mode.", "Back saves the edited", "weather or color."};
  static const char* const clock[] = {"Set the time and date", "formats, timezone and", "clock hand appearance.", "Sync clock requests", "network time again.", "Timezone choices are", "fixed UTC offsets;", "adjust for daylight", "saving time yourself."};
  static const char* const screen[] = {"Contrast adjusts the", "OLED display level.", "Timeout sets when the", "display goes to sleep.", "Unlimited may cause", "OLED burn-in. Border", "sets the text halo."};
  static const char* const settings[] = {"Choose weather units", "and your ZIP code.", "Connect shows network", "and WLED details.", "Reboot restarts Fluxie.", "Factory reset clears", "settings, Wi-Fi and", "presets after you", "confirm the reset."};
  static const char* const setup[] = {"Connect to the setup", "Wi-Fi if requested.", "Default password:", DEFAULT_AP_PASS, "If changed, use your", "custom password.", "Open the shown address", "to join your network.", "The clock syncs when", "internet is available.", "Use Clock settings to", "choose your timezone."};
  static const char* const connect[] = {"Turn to see WLED and", "Wi-Fi details, the", "IP and .local address.", "If setup mode is on,", "its network and IP", "appear here too.", "Back returns."};
  switch (page) {
    case FluxieMenuPage::HELP_CONNECT: count = sizeof(connect)/sizeof(*connect); return connect;
    case FluxieMenuPage::HELP_CONTROLS: count = sizeof(controls)/sizeof(*controls); return controls;
    case FluxieMenuPage::HELP_WEATHER: count = sizeof(weatherHelp)/sizeof(*weatherHelp); return weatherHelp;
    case FluxieMenuPage::HELP_LIGHT: count = sizeof(light)/sizeof(*light); return light;
    case FluxieMenuPage::HELP_PANES: count = sizeof(panes)/sizeof(*panes); return panes;
    case FluxieMenuPage::HELP_CLOCK: count = sizeof(clock)/sizeof(*clock); return clock;
    case FluxieMenuPage::HELP_DISPLAY: count = sizeof(screen)/sizeof(*screen); return screen;
    case FluxieMenuPage::HELP_SETTINGS: count = sizeof(settings)/sizeof(*settings); return settings;
    default: count = sizeof(setup)/sizeof(*setup); return setup;
  }
}

// turn scrolls the visible lines; Back returns to the topic list.
void FluxieUI::drawHelp(FluxieMenuPage page) {
  static const char* const titles[] = {"Controls", "Weather", "Light", "Panes", "Clock", "Display", "Settings", "Setup", "Connect"};
  const uint8_t index = uint8_t(page) - uint8_t(FluxieMenuPage::HELP_CONTROLS);
  drawHeader(titles[index]);
  uint8_t count;
  const char* const* lines = helpLines(page, count);
  for (uint8_t i = 0; i < 4 && helpScroll + i < count; i++) display->gfx().drawStr(1, 24 + i * 12, lines[helpScroll + i]);
  if (helpScroll) display->gfx().drawGlyph(122, 22, '^');
  if (helpScroll + 4 < count) display->gfx().drawGlyph(122, 60, 'v');
}

// controls: a title, the current value, and a bar or active digit.
void FluxieUI::drawControlPage(FluxieMenuPage page) {
  char buf[48];

  switch (page) {
    case FluxieMenuPage::LEDS_WEATHER_SPEED:
      drawHeader("Blend speed");
      if (weatherPane) {
        snprintf(buf, sizeof(buf), "Speed: %u / 10", unsigned(weatherPane->blendSpeed));
        display->gfx().drawStr(4, 28, buf);
        display->gfx().drawStr(4, 41, "Slow          Fast");
        display->gfx().drawFrame(4, 49, 120, 10);
        display->gfx().drawBox(6, 51, (weatherPane->blendSpeed - 1) * 116 / 9, 6);
      }
      break;
    case FluxieMenuPage::LEDS_BRIGHTNESS:
      drawHeader("Light brightness");
      // the displayed scale follows the selected adjustment mode.
      snprintf(buf, sizeof(buf), "%s: %u%%", visualBrightness ? "Visual" : "Standard", visualBrightness ? unsigned(visualBrightnessPercent()) : unsigned(bri * 100 / 255));
      display->gfx().drawStr(4, 28, buf);
      display->gfx().drawStr(4, 40, "Press: change scale");
      display->gfx().drawFrame(4, 48, 120, 10);
      display->gfx().drawBox(6, 50, visualBrightness ? visualBrightnessPercent() * 116 / 100 : bri * 116 / 255, 6);
      break;
    case FluxieMenuPage::PANE_COLOR:
    case FluxieMenuPage::LEDS_COLOR: {
      const uint8_t channel = colorDigitIndex / 3;
      static const char* const names[] = {"Red", "Green", "Blue"};
      snprintf(buf, sizeof(buf), "%s: %s", page == FluxieMenuPage::PANE_COLOR ? "Pane" : "Solid", names[channel]);
      drawHeader(buf);
      char digits[4];
      snprintf(digits, sizeof(digits), "%03u", unsigned((editingColor >> (16 - channel * 8)) & 255));
      U8G2& g = display->gfx();
      g.setFont(u8g2_font_logisoso24_tn);
      const int x = (128 - g.getStrWidth(digits)) / 2;
      g.drawStr(x, 46, digits);
      char prefix[4];
      strlcpy(prefix, digits, sizeof(prefix));
      const uint8_t digitIndex = colorDigitIndex % 3;
      prefix[digitIndex] = 0;
      const char digit[] = {digits[digitIndex], 0};
      g.drawHLine(x + g.getStrWidth(prefix), 51, g.getStrWidth(digit));
      g.setFont(u8g2_font_6x10_tf);
      snprintf(buf, sizeof(buf), "R%03u G%03u B%03u", unsigned((editingColor >> 16) & 255), unsigned((editingColor >> 8) & 255), unsigned(editingColor & 255));
      g.drawStr((128 - g.getStrWidth(buf)) / 2, 63, buf);
      break;
    }
    case FluxieMenuPage::SETTINGS_SLEEP: {
      drawHeader("Screen timeout");
      if (timeoutConfirmPending) {
        display->gfx().drawStr(4, 25, "OLED burn-in risk");
        display->gfx().drawStr(4, 37, "Keep screen on?");
        display->gfx().drawFrame(timeoutConfirmAccept ? 65 : 1, 44, 62, 17);
        display->gfx().drawStr(9, 56, "Cancel");
        display->gfx().drawStr(75, 56, "Enable");
        break;
      }
      if (!displayTimeoutMs) snprintf(buf, sizeof(buf), "Unlimited");
      else {
        const uint32_t seconds = displayTimeoutMs / 1000UL;
        if (seconds < 60) snprintf(buf, sizeof(buf), "%lu sec", (unsigned long)seconds);
        else if (seconds % 60) snprintf(buf, sizeof(buf), "%lu min %lu sec", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
        else snprintf(buf, sizeof(buf), "%lu min", (unsigned long)(seconds / 60));
      }
      display->gfx().drawStr(4, 27, buf);
      display->gfx().drawStr(4, 41, displayTimeoutMs ? "Turn to adjust" : "OLED burn-in risk");
      display->gfx().drawFrame(4, 49, 120, 10);
      const int width = timeoutSlot(displayTimeoutMs) * 116 / TIMEOUT_UNLIMITED_SLOT;
      if (width > 0) display->gfx().drawBox(6, 51, width, 6);
      break;
    }
    case FluxieMenuPage::SETTINGS_FOLLOW_DISTANCE:
      drawHeader("Follow distance");
      snprintf(buf, sizeof(buf), "Along hand: %u%%", unsigned(clockFollowDistance));
      display->gfx().drawStr(4, 28, buf);
      display->gfx().drawStr(4, 40, "Center         Tip");
      display->gfx().drawFrame(4, 48, 120, 10);
      display->gfx().drawBox(6, 50, clockFollowDistance * 116 / 100, 6);
      break;
    case FluxieMenuPage::SETTINGS_SCREEN_BRI:
      drawHeader("Display contrast");
      // display: OLED contrast, separate from LED brightness.
      snprintf(buf, sizeof(buf), "Contrast: %d", contrastValue);
      display->gfx().drawStr(4, 28, buf);
      display->gfx().drawFrame(4, 48, 120, 10);
      display->gfx().drawBox(6, 50, (contrastValue * 116) / 255, 6);
      break;
    case FluxieMenuPage::SETTINGS_ZIP: {
      // ZIP: large centered digits, with the active digit underlined.
      drawHeader("Weather ZIP code");
      display->gfx().setFont(u8g2_font_logisoso24_tn);
      const int x = (128 - display->gfx().getStrWidth(editingZip)) / 2;
      display->gfx().drawStr(x, 46, editingZip);
      // measure the prefix so the marker follows the large font's spacing.
      char prefix[6];
      strlcpy(prefix, editingZip, sizeof(prefix));
      prefix[zipDigitIndex] = '\0';
      const char digit[] = {editingZip[zipDigitIndex], '\0'};
      display->gfx().drawHLine(x + display->gfx().getStrWidth(prefix), 51, display->gfx().getStrWidth(digit));
      display->gfx().setFont(u8g2_font_6x10_tf);
      break;
    }
    case FluxieMenuPage::SETTINGS_REBOOT:
      drawHeader("Reboot");
      display->gfx().drawStr(4, 27, "Restart Fluxie?");
      display->gfx().drawFrame(rebootConfirmed ? 68 : 0, 44, 60, 17);
      display->gfx().drawStr(8, 56, "Cancel");
      display->gfx().drawStr(80, 56, "Reboot");
      break;
    case FluxieMenuPage::SETTINGS_NETWORK_RESET:
      drawHeader("Network reset");
      display->gfx().drawStr(4, 24, "Clear Wi-Fi and IP?");
      display->gfx().drawStr(4, 36, "Restart for setup");
      display->gfx().drawFrame(networkResetConfirmed ? 68 : 0, 44, 60, 17);
      display->gfx().drawStr(8, 56, "Cancel");
      display->gfx().drawStr(80, 56, "Reset");
      break;
    case FluxieMenuPage::SETTINGS_FACTORY_RESET:
      drawFactoryReset();
      break;
    case FluxieMenuPage::CONNECT:
    case FluxieMenuPage::SETTINGS_WIFI_INFO:
      drawNetworkInfo();
      break;
    default:
      break;
  }
}

// show Wi-Fi and setup AP independently because both can be active at once.
void FluxieUI::drawNetworkInfo() {
  drawHeader("Connect");
  U8G2& g = display->gfx();
  const bool connected = WiFi.status() == WL_CONNECTED;
  for (uint8_t row = 0; row < 4 && connectScroll + row < CONNECT_LINE_COUNT; row++) {
    char buf[64];
    switch (connectScroll + row) {
      case 0: snprintf(buf, sizeof(buf), "Name: %s", serverDescription); break;
      case 1: snprintf(buf, sizeof(buf), "WLED: %s", versionString); break;
      case 2: snprintf(buf, sizeof(buf), "Wi-Fi: %s", connected ? "connected" : "disconnected"); break;
      case 3: snprintf(buf, sizeof(buf), "Network: %s", connected ? WiFi.SSID().c_str() : "--"); break;
      case 4: snprintf(buf, sizeof(buf), "IP: %s", connected ? WiFi.localIP().toString().c_str() : "--"); break;
      case 5:
        if (!cmDNS[0]) snprintf(buf, sizeof(buf), "Hostname: disabled");
        else snprintf(buf, sizeof(buf), "Host: %s.local", cmDNS);
        break;
      case 6:
        if (connected) snprintf(buf, sizeof(buf), "Signal: %ld dBm", long(WiFi.RSSI()));
        else snprintf(buf, sizeof(buf), "Signal: --");
        break;
      case 7: snprintf(buf, sizeof(buf), "Setup AP: %s", apActive ? (apSSID[0] ? apSSID : "WLED-AP") : "off"); break;
      default: snprintf(buf, sizeof(buf), "AP IP: %s", apActive ? WiFi.softAPIP().toString().c_str() : "--"); break;
    }
    display->drawScrollingStr(2, 24 + row * 12, 116, buf, millis(), 14, 64);
  }
  if (connectScroll) g.drawGlyph(122, 22, '^');
  if (connectScroll + 4 < CONNECT_LINE_COUNT) g.drawGlyph(122, 60, 'v');
}

const char* FluxieUI::menuPageTitle(FluxieMenuPage page) {
  switch (page) {
    case FluxieMenuPage::ROOT: return "Fluxie";
    case FluxieMenuPage::LEDS: return "Light";
    case FluxieMenuPage::LEDS_MODE: return "Light mode";
    case FluxieMenuPage::PANES: return "Panes";
    case FluxieMenuPage::PANE_SETTINGS: return "Pane settings";
    case FluxieMenuPage::LEDS_SOLID: return "Solid";
    case FluxieMenuPage::LEDS_WEATHER: return "Weather light";
    case FluxieMenuPage::EXTRAS: return "Extras";
    case FluxieMenuPage::CLOCK_SETTINGS: return "Clock settings";
    case FluxieMenuPage::DISPLAY_SETTINGS: return "Display";
    case FluxieMenuPage::SETTINGS: return "Settings";
    case FluxieMenuPage::SETTINGS_UNITS: return "Units";
    case FluxieMenuPage::SETTINGS_CLOCK_HANDS: return "Clock hands";
    case FluxieMenuPage::HELP: return "Help";
    default: return "Menu";
  }
}

const char* FluxieUI::menuItemLabel(FluxieMenuPage page, uint8_t row) const {
  if (page == FluxieMenuPage::EXTRAS && row == 1)
    return apBehavior == AP_BEHAVIOR_ALWAYS ? "Keep setup AP: on" : "Keep setup AP: off";
  if (page == FluxieMenuPage::DISPLAY_SETTINGS && row == 2) {
    static const char* const labels[] = {"Border: 0 px", "Border: 1 px", "Border: 2 px", "Border: 3 px"};
    return labels[clockDigitBorder];
  }
  if (page == FluxieMenuPage::CLOCK_SETTINGS) {
    if (row == 0) return use12Hour ? "Time: 12 hour" : "Time: 24 hour";
    if (row == 1) {
      static char label[32];
      if (toki.getTimeSource() == TOKI_TS_NONE) snprintf(label, sizeof(label), "Date type: --");
      else if (clockDateFormat == 1) snprintf(label, sizeof(label), "Date type: %02d/%02d", month(localTime), day(localTime));
      else snprintf(label, sizeof(label), "Date type: %s. %u", monthShortStr(month(localTime)), unsigned(day(localTime)));
      return label;
    }
    if (row == 5) {
      static const char* const labels[] = {"View: centered", "View: hour hand", "View: minute hand", "View: second hand"};
      return labels[clockFollowHand];
    }
    if (row == 6) {
      static char label[32];
      snprintf(label, sizeof(label), "Follow distance: %u%%", unsigned(clockFollowDistance));
      return label;
    }
  }
  if (page == FluxieMenuPage::LEDS_MODE && weatherPane) {
    const bool selected = strip.getMainSegment().mode == weatherPane->modeIdForChoice(row);
    if (row == 0) return selected ? "Solid *" : "Solid";
    if (row == 1) return selected ? "Weather *" : "Weather";
    if (row == 2) return selected ? "Demo *" : "Demo";
  }
  if (page == FluxieMenuPage::LEDS_WEATHER && weatherPane) {
    if (row == 1) return weatherPane->blendConditions ? "Blend: on" : "Blend: off";
    if (row == 2) {
      static char label[32];
      snprintf(label, sizeof(label), "Effect: %s", FluxieWeatherPane::weatherEffectName(weatherPane->weatherEffect));
      return label;
    }
  }
  if (page == FluxieMenuPage::PANE_SETTINGS && weatherPane) {
    static char label[40];
    if (row == 0) snprintf(label, sizeof(label), "Weather: %s", FluxieWeatherPane::conditionName(weatherPane->conditions[weatherPane->pane]));
    else snprintf(label, sizeof(label), "Color: #%06lX", (unsigned long)weatherPane->colors[weatherPane->pane]);
    return label;
  }
  if (page == FluxieMenuPage::SETTINGS_CLOCK_HANDS) {
    if (row == 0) return clockHandsVisible ? "Hands: on" : "Hands: off";
    if (row == 1) return clockHandsTapered ? "Style: tapered" : "Style: straight";
    if (row == 2) return clockHandThickness == 1 ? "Thickness: thin" : clockHandThickness == 3 ? "Thickness: bold" : "Thickness: medium";
    if (row == 3) return clockSeconds ? "Seconds: on" : "Seconds: off";
  }
  if (page == FluxieMenuPage::SETTINGS_UNITS) {
    if (row == 0) return useFahrenheit ? "Temperature: F" : "Temperature: C";
    if (row == 1) return useInches ? "Rain: inches" : "Rain: mm";
    if (row == 2) return useMph ? "Wind: mph" : "Wind: km/h";
  }
  return FluxieMenu::label(page, row);
}

// reset: explain what gets erased, then offer cancel or reset. cancel is the default.
void FluxieUI::drawFactoryReset() {
  drawHeader("Factory reset");
  display->gfx().drawStr(4, 25, "Erase all settings?");
  display->gfx().drawStr(4, 37, "Wi-Fi + presets too");
  display->gfx().drawFrame(factoryResetConfirmed ? 68 : 0, 44, 60, 17);
  display->gfx().drawStr(8, 56, "Cancel");
  display->gfx().drawStr(80, 56, "Reset");
}
