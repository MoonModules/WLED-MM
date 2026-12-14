#pragma once

bool FluxieUI::isPress(FluxieInputEvent event) {
  return event == FluxieInputEvent::ENCODER_PRESS || event == FluxieInputEvent::CONFIRM_PRESS;
}

int FluxieUI::turnDirection(FluxieInputEvent event) {
  if (event == FluxieInputEvent::ENCODER_LEFT) return -1;
  if (event == FluxieInputEvent::ENCODER_RIGHT) return 1;
  return 0;
}

// waking uses up the first input. otherwise, only the visible screen handles it.
void FluxieUI::handleInput(FluxieInputEvent event) {
  if (event == FluxieInputEvent::NONE) return;
  lastActivityMs = millis();
  dirty = true;
  if (display->sleeping()) {
    display->wake();
    return;
  }
  if (noticeActive) {
    if (isPress(event) || event == FluxieInputEvent::BACK_PRESS) noticeActive = false;
    return;
  }

  // interrupt the previous slide on new input.
  slidePending = false;
  screenSlide.reset(1);
  const FluxieScreen previousScreen = currentScreen;
  const FluxieMenuPage previousPage = menu.page();
  const uint8_t previousSelection = menu.selection();
  const uint8_t previousLevel = menu.level();
  returningToClock = false;
  switch (currentScreen) {
    case FluxieScreen::CLOCK_SETUP:
      if (event == FluxieInputEvent::BACK_PRESS) {
        currentScreen = clockSetupReturnScreen;
        clockSyncRequested = false;
      } else if (isPress(event)) {
        syncNetworkTime();
      }
      break;
    case FluxieScreen::MENU:
      handleMenuInput(event);
      break;
    case FluxieScreen::WEATHER_DASHBOARD:
      handleWeatherDashboardInput(event);
      break;
    case FluxieScreen::CLOCK:
      if (event == FluxieInputEvent::BACK_PRESS) togglePower();
      else if (isPress(event) && toki.getTimeSource() == TOKI_TS_NONE) syncNetworkTime();
      else {
        currentScreen = FluxieScreen::MENU;
        menu.begin(lastRootSelection);
        resetOrbit();
        orbitEntry.reset(0);
        orbitEntry.animateTo(1, millis(), FluxieMotion::ROOT_TRANSITION_MS);
      }
      break;
  }
  const bool changed = currentScreen != previousScreen ||
                       (currentScreen == FluxieScreen::MENU && menu.page() != previousPage);
  if (!changed) return;
  if (previousScreen == FluxieScreen::CLOCK && currentScreen == FluxieScreen::MENU) return;
  if (previousScreen == FluxieScreen::MENU && previousPage == FluxieMenuPage::ROOT &&
      currentScreen == FluxieScreen::CLOCK) {
    // keep the logical clock active while the camera travels back to its center.
    orbitEntry.animateTo(0, millis(), FluxieMotion::ROOT_TRANSITION_MS);
    returningToClock = true;
    return;
  }
  const bool backward = event == FluxieInputEvent::BACK_PRESS ||
                        (previousScreen == FluxieScreen::MENU && currentScreen == FluxieScreen::MENU && menu.level() < previousLevel);
  float angle = 0;
  if (previousScreen == FluxieScreen::MENU && previousPage == FluxieMenuPage::ROOT)
    angle = FluxieMenu::rootAngle(previousSelection);
  else if (currentScreen == FluxieScreen::MENU && menu.page() == FluxieMenuPage::ROOT)
    angle = FluxieMenu::rootAngle(menu.selection());
  if (backward) angle += 3.14159265f;
  const bool touchesRoot = (previousScreen == FluxieScreen::MENU && previousPage == FluxieMenuPage::ROOT) ||
                           (currentScreen == FluxieScreen::MENU && menu.page() == FluxieMenuPage::ROOT);
  startScreenSlide(angle, touchesRoot ? FluxieMotion::ROOT_TRANSITION_MS : FluxieMotion::TRANSITION_MS);
}

// lists browse; leaves edit. unit rows change in place instead of opening more pages.
void FluxieUI::handleMenuInput(FluxieInputEvent event) {
  if (FluxieMenu::isLeafPage(menu.page())) {
    handleLeafInput(menu.page(), event);
    return;
  }
  if (event == FluxieInputEvent::BACK_PRESS) {
    if (!menu.back()) currentScreen = FluxieScreen::CLOCK;
    else if (menu.page() == FluxieMenuPage::ROOT) resetOrbit();
    return;
  }
  const int direction = turnDirection(event);
  if (direction != 0) {
    menu.move(direction);
    if (menu.page() == FluxieMenuPage::ROOT) {
      lastRootSelection = menu.selection();
      requestSettingsSave();
      const uint32_t now = millis();
      // rebase after settling to keep the continuous position precise indefinitely.
      if (!orbitPosition.active(now)) orbitPosition.reset(float((menu.selection() + menu.itemCount() - direction) % menu.itemCount()));
      orbitPosition.animateTo(orbitPosition.target() + direction, now, FluxieMotion::NAVIGATION_MS);
    }
    return;
  }
  if (!isPress(event)) return;

  if (menu.page() == FluxieMenuPage::ROOT && FluxieMenu::rootIcon(menu.selection()) == FluxieMenuIcon::Weather) {
    switchToWeatherDashboard();
    return;
  }
  if (menu.page() == FluxieMenuPage::PANES && weatherPane) weatherPane->pane = menu.selection();
  if (menu.page() == FluxieMenuPage::LEDS_MODE && weatherPane && menu.selection() == 2) {
    if (!weatherPane->applyMode(menu.selection())) showNotice("Mode unavailable", "No effect slot");
    else requestSettingsSave();
    return;
  }
  if (menu.page() == FluxieMenuPage::LEDS_WEATHER && weatherPane && menu.selection() < 3) {
    switch (menu.selection()) {
      case 0:
        if (!weatherPane->applyMode(1)) { showNotice("Mode unavailable", "No effect slot"); return; }
        break;
      case 1: weatherPane->blendConditions = !weatherPane->blendConditions; break;
      case 2: weatherPane->weatherEffect = (weatherPane->weatherEffect + 1) % FluxieWeatherPane::WEATHER_EFFECT_COUNT; break;
    }
    requestSettingsSave();
    return;
  }
  if (menu.page() == FluxieMenuPage::LEDS_SOLID && menu.selection() == 0 && weatherPane) {
    if (!weatherPane->applyMode(0)) showNotice("Mode unavailable", "No effect slot");
    else requestSettingsSave();
    return;
  }
  if (menu.page() == FluxieMenuPage::EXTRAS && menu.selection() == 1) {
    toggleForceAP();
    return;
  }
  if (menu.page() == FluxieMenuPage::DISPLAY_SETTINGS && menu.selection() == 2) {
    clockDigitBorder = (clockDigitBorder + 1) % 4;
    requestSettingsSave();
    return;
  }
  if (menu.page() == FluxieMenuPage::CLOCK_SETTINGS) {
    if (menu.selection() == 0) {
      use12Hour = !use12Hour;
      requestSettingsSave();
      return;
    }
    if (menu.selection() == 1) {
      clockDateFormat = (clockDateFormat + 1) % 2;
      requestSettingsSave();
      return;
    }
    if (menu.selection() == 5) {
      clockFollowHand = (clockFollowHand + 1) % 4;
      requestSettingsSave();
      return;
    }
    if (menu.selection() == 3) {
      syncNetworkTime();
      return;
    }
  }
  if (menu.page() == FluxieMenuPage::SETTINGS_CLOCK_HANDS) {
    switch (menu.selection()) {
      case 0: clockHandsVisible = !clockHandsVisible; break;
      case 1: clockHandsTapered = !clockHandsTapered; break;
      case 2: clockHandThickness = clockHandThickness % 3 + 1; break;
      case 3: clockSeconds = !clockSeconds; break;
    }
    requestSettingsSave();
    return;
  }
  if (menu.page() == FluxieMenuPage::SETTINGS_UNITS) {
    switch (menu.selection()) {
      case 0: useFahrenheit = !useFahrenheit; break;
      case 1: useInches = !useInches; break;
      case 2: useMph = !useMph; break;
    }
    requestSettingsSave();
    return;
  }

  menu.select();
  if (weatherPane && (menu.page() == FluxieMenuPage::PANE_COLOR || menu.page() == FluxieMenuPage::LEDS_COLOR)) {
    editingColor = menu.page() == FluxieMenuPage::PANE_COLOR ? weatherPane->colors[weatherPane->pane] : weatherPane->solidColor;
    colorDigitIndex = 0;
  }
  if (weatherPane && menu.page() == FluxieMenuPage::PANE_WEATHER) editingCondition = weatherPane->conditions[weatherPane->pane];
  if (menu.page() == FluxieMenuPage::EXTRA_PATTERN) editingPattern = strip.getMainSegment().mode;
  if (menu.page() >= FluxieMenuPage::HELP_CONTROLS && menu.page() <= FluxieMenuPage::HELP_CONNECT) helpScroll = 0;
  if (menu.page() == FluxieMenuPage::SETTINGS_TIMEZONE) {
    uint8_t count;
    const TimezoneOption* options = timezoneOptions(count);
    const int offset = timezoneOffsetMinutes();
    editingTimezone = 0;
    for (uint8_t i = 1; i < count; i++) {
      if (abs(options[i].minutes - offset) < abs(options[editingTimezone].minutes - offset)) editingTimezone = i;
    }
  }
  if (menu.page() == FluxieMenuPage::CONNECT || menu.page() == FluxieMenuPage::SETTINGS_WIFI_INFO) connectScroll = 0;
  if (menu.page() == FluxieMenuPage::SETTINGS_SLEEP) timeoutConfirmPending = false;
  if (menu.page() == FluxieMenuPage::SETTINGS_FACTORY_RESET) factoryResetConfirmed = false;
  if (menu.page() == FluxieMenuPage::SETTINGS_NETWORK_RESET) networkResetConfirmed = false;
  if (menu.page() == FluxieMenuPage::SETTINGS_REBOOT) rebootConfirmed = false;
  if (menu.page() == FluxieMenuPage::SETTINGS_ZIP) {
    zipDigitIndex = 0;
    memset(editingZip, '0', 5);
    // config may contain a longer postal code. the OLED editor only handles five digits.
    const char* zip = weather->getZipCode();
    for (uint8_t i = 0; i < 5 && zip[i]; i++) {
      if (zip[i] >= '0' && zip[i] <= '9') editingZip[i] = zip[i];
    }
  }
}

void FluxieUI::switchToWeatherDashboard() {
  currentScreen = FluxieScreen::WEATHER_DASHBOARD;
  weatherView = WeatherSubView::OVERVIEW;
  weatherSlideX = 0;
  weatherDailyIndex = 0;
  forecastScrollX = 0;
  forecastCursorX = 0;
  forecastAnimating = false;
  dirty = true;
}

// turn through weather pages and forecast days. any press refreshes.
void FluxieUI::handleWeatherDashboardInput(FluxieInputEvent event) {
  if (event == FluxieInputEvent::BACK_PRESS) {
    if (weatherView == WeatherSubView::DAILY_LIST) changeWeatherView(WeatherSubView::OVERVIEW, -1);
    else {
      currentScreen = FluxieScreen::MENU;
      resetOrbit();
    }
    return;
  }
  if (isPress(event)) {
    if (weather) weather->refresh();
    return;
  }
  if (!weather || !weather->get().valid) return;

  const int direction = turnDirection(event);
  if (direction == 0) return;

  // one click selects one day. left before today returns to precipitation.
  if (weatherView == WeatherSubView::DAILY_LIST) {
    const int nextDay = weatherDailyIndex + direction;
    if (nextDay < 0) changeWeatherView(WeatherSubView::HOURLY_PRECIP, -1);
    else if (nextDay < weather->get().dailyCount) weatherDailyIndex = nextDay;
    return;
  }
  // weather pages form one strip. the overview is the left edge.
  const int nextView = static_cast<int>(weatherView) + direction;
  if (nextView >= 0 && nextView <= static_cast<int>(WeatherSubView::DAILY_LIST)) {
    changeWeatherView(static_cast<WeatherSubView>(nextView), direction);
  }
}

// turn edits the value; press finishes and Back also saves ZIP edits.
void FluxieUI::handleLeafInput(FluxieMenuPage page, FluxieInputEvent event) {
  if (page == FluxieMenuPage::SETTINGS_SLEEP && timeoutConfirmPending) {
    if (event == FluxieInputEvent::BACK_PRESS) {
      timeoutConfirmPending = false;
    } else if (turnDirection(event) != 0) {
      timeoutConfirmAccept = turnDirection(event) > 0;
    } else if (isPress(event)) {
      if (timeoutConfirmAccept) {
        displayTimeoutMs = 0;
        requestSettingsSave();
      }
      timeoutConfirmPending = false;
    }
    return;
  }
  if (event == FluxieInputEvent::BACK_PRESS) {
    if (page == FluxieMenuPage::SETTINGS_ZIP) {
      weather->setZipCode(editingZip);
      requestSettingsSave();
    } else if (page == FluxieMenuPage::PANE_COLOR || page == FluxieMenuPage::LEDS_COLOR) {
      saveColorEdit(page);
    } else if (page == FluxieMenuPage::PANE_WEATHER && weatherPane) {
      weatherPane->conditions[weatherPane->pane] = editingCondition;
      requestSettingsSave();
    }
    menu.back();
    return;
  }

  const bool pressed = isPress(event);
  const int direction = turnDirection(event);

  if (page == FluxieMenuPage::CONNECT || page == FluxieMenuPage::SETTINGS_WIFI_INFO) {
    if (direction) connectScroll = constrain(int(connectScroll) + direction, 0, int(CONNECT_LINE_COUNT) - 4);
    else if (pressed) menu.back();
    return;
  }

  if (page == FluxieMenuPage::LEDS_BRIGHTNESS && pressed) {
    visualBrightness = !visualBrightness;
    requestSettingsSave();
    return;
  }

  if (page >= FluxieMenuPage::HELP_CONTROLS && page <= FluxieMenuPage::HELP_CONNECT) {
    uint8_t count;
    helpLines(page, count);
    if (direction && count > 4) helpScroll = constrain(int(helpScroll) + direction, 0, int(count) - 4);
    else if (pressed) menu.back();
    return;
  }
  if (page == FluxieMenuPage::SETTINGS_TIMEZONE) {
    uint8_t count;
    const TimezoneOption* options = timezoneOptions(count);
    if (direction && count) {
      const int next = constrain(int(editingTimezone) + direction, 0, int(count) - 1);
      if (next != editingTimezone) { editingTimezone = next; setTimezone(options[next].minutes); }
    } else if (pressed) menu.back();
    return;
  }

  // edit decimal digits individually, keeping each RGB channel within 0..255.
  if (page == FluxieMenuPage::PANE_COLOR || page == FluxieMenuPage::LEDS_COLOR) {
    if (direction) {
      const uint8_t shift = 16 - (colorDigitIndex / 3) * 8;
      const int place = colorDigitIndex % 3 == 0 ? 100 : colorDigitIndex % 3 == 1 ? 10 : 1;
      const int channel = (editingColor >> shift) & 255;
      const int digit = (channel / place) % 10;
      int replacement = digit;
      // skip digit values that would put the channel above 255.
      do {
        replacement = (replacement + direction + 10) % 10;
      } while (channel + (replacement - digit) * place > 255);
      const int next = channel + (replacement - digit) * place;
      editingColor = (editingColor & ~(0xFFUL << shift)) | (uint32_t(next) << shift);
    } else if (pressed && ++colorDigitIndex == 9) {
      saveColorEdit(page);
      menu.back();
    }
    return;
  }
  if (page == FluxieMenuPage::PANE_WEATHER) {
    if (direction) editingCondition = (editingCondition + FluxieWeatherPane::CONDITION_COUNT + direction) % FluxieWeatherPane::CONDITION_COUNT;
    else if (pressed) {
      if (weatherPane) { weatherPane->conditions[weatherPane->pane] = editingCondition; requestSettingsSave(); }
      menu.back();
    }
    return;
  }
  if (page == FluxieMenuPage::EXTRA_PATTERN) {
    if (direction && strip.getModeCount()) {
      // reserved effect slots are not selectable.
      for (uint16_t tries = 0; tries < strip.getModeCount(); tries++) {
        editingPattern = (editingPattern + strip.getModeCount() + direction) % strip.getModeCount();
        if (strncmp_P("RSVD", strip.getModeData(editingPattern), 4) != 0) break;
      }
    } else if (pressed) {
      for (uint16_t i = 0; i < strip.getSegmentsNum(); i++) {
        Segment& segment = strip.getSegment(i);
        if (segment.isActive()) segment.setMode(editingPattern);
      }
      if (weatherPane) weatherPane->savedMode = 255;
      requestSettingsSave();
      stateUpdated(CALL_MODE_DIRECT_CHANGE);
      menu.back();
    }
    return;
  }

  if (page == FluxieMenuPage::SETTINGS_REBOOT) {
    if (direction != 0) rebootConfirmed = !rebootConfirmed;
    else if (pressed) {
      if (rebootConfirmed) {
        if (settingsSavePending) {
          settingsSavePending = false;
          doSerializeConfig = true;
        }
        doReboot = true;
      } else menu.back();
    }
    return;
  }

  if (page == FluxieMenuPage::SETTINGS_NETWORK_RESET) {
    if (direction) networkResetConfirmed = !networkResetConfirmed;
    else if (pressed) {
      if (networkResetConfirmed) executeNetworkReset();
      else menu.back();
    }
    return;
  }

  if (page == FluxieMenuPage::SETTINGS_FACTORY_RESET) {
    if (direction != 0) factoryResetConfirmed = !factoryResetConfirmed;
    else if (pressed) {
      if (factoryResetConfirmed) executeFactoryReset();
      else menu.back();
    }
    return;
  }

  if (page == FluxieMenuPage::SETTINGS_ZIP) {
    if (direction != 0) {
      editingZip[zipDigitIndex] = '0' + (editingZip[zipDigitIndex] - '0' + direction + 10) % 10;
    } else if (pressed) {
      zipDigitIndex++;
      if (zipDigitIndex == 5) {
        zipDigitIndex = 0;
        weather->setZipCode(editingZip);
        requestSettingsSave();
        menu.back();
      }
    }
    return;
  }

  if (pressed) {
    menu.back();
    return;
  }
  if (direction == 0) return;

  switch (page) {
    case FluxieMenuPage::LEDS_BRIGHTNESS: adjustBrightness(direction); break;
    case FluxieMenuPage::LEDS_WEATHER_SPEED:
      if (weatherPane) { weatherPane->blendSpeed = constrain(int(weatherPane->blendSpeed) + direction, 1, 10); requestSettingsSave(); }
      break;
    case FluxieMenuPage::SETTINGS_FOLLOW_DISTANCE:
      clockFollowDistance = constrain(int(clockFollowDistance) + direction * 5, 0, 100);
      requestSettingsSave();
      break;
    case FluxieMenuPage::SETTINGS_SCREEN_BRI: adjustScreenBrightness(direction * 16); break;
    case FluxieMenuPage::SETTINGS_SLEEP: adjustDisplayTimeout(direction); break;
    default: break;
  }
}

// start from the visible frame, so quick direction changes do not jump backwards.
void FluxieUI::changeWeatherView(WeatherSubView view, int direction) {
  if (view == weatherView) return;
  memcpy(weatherSlideFrom, display->gfx().getBufferPtr(), sizeof(weatherSlideFrom));
  weatherSlideDirection = direction > 0 ? 1 : -1;
  weatherSlideX = weatherSlideDirection * 128;
  // the forecast always opens on today.
  if (view == WeatherSubView::DAILY_LIST) {
    weatherDailyIndex = 0;
    forecastScrollX = 0;
    forecastCursorX = 0;
    forecastAnimating = false;
  }
  weatherView = view;
  dirty = true;
}
