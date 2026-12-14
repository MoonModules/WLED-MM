#pragma once

// weather: current conditions, hourly graphs, and daily summaries.
void FluxieUI::drawWeatherDashboard() {
  if (!weather || !weather->get().valid) {
    drawWeatherError();
    return;
  }

  switch (weatherView) {
    case WeatherSubView::OVERVIEW:
      drawWeatherOverview();
      break;
    case WeatherSubView::HOURLY_TEMP:
      drawTemperatureGraph();
      break;
    case WeatherSubView::HOURLY_PRECIP:
      drawPrecipitationGraph();
      break;
    case WeatherSubView::DAILY_LIST:
      drawForecast();
      break;
  }
}

// show where this forecast is for. long names scroll clear of the back arrow.
void FluxieUI::drawWeatherHeader(const char* title) {
  const FluxieWeatherData& w = weather->get();
  char buf[64];
  if (w.locationName[0]) snprintf(buf, sizeof(buf), "%s - %s", title, w.locationName);
  else if (weather->getZipCode()[0]) snprintf(buf, sizeof(buf), "%s - %s", title, weather->getZipCode());
  else snprintf(buf, sizeof(buf), "%s - %.2f, %.2f", title, weather->getLatitude(), weather->getLongitude());
  drawHeader(buf);
}

// group weather codes by the icon they need.
const uint8_t* FluxieUI::getWeatherIcon(uint16_t code) {
  if (code == 0) return icon_sun_16;
  if (code <= 48) return icon_cloud_16;
  if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) return icon_snow_16;
  if (code >= 95) return icon_storm_16;
  if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return icon_rain_16;
  return icon_cloud_16;
}

// weather now: icon, temperature, conditions, wind, and today's rain. errors mark old data.
void FluxieUI::drawWeatherOverview() {
  const FluxieWeatherData& w = weather->get();
  drawWeatherHeader(w.errorMessage[0] ? "Weather (old)" : "Weather");
  if (w.weatherCodeValid) display->gfx().drawXBMP(2, 16, 16, 16, getWeatherIcon(w.weatherCode));
  else display->gfx().drawStr(2, 28, "--");
  char buf[64];
  snprintf(buf, sizeof(buf), "%.1f%s feels %.1f%s", toDisplayTemp(w.temperature), tempUnitSymbol(), toDisplayTemp(w.feelsLike), tempUnitSymbol());
  drawScroll(22, 24, 104, buf);
  drawScroll(22, 36, 104, w.description);
  snprintf(buf, sizeof(buf), "Hum %d%%  Wind %.0f%s", w.humidity, toDisplayWind(w.windSpeed), windUnitSymbol());
  drawScroll(4, 49, 120, buf);
  if (w.errorMessage[0]) {
    drawScroll(4, 61, 120, w.errorMessage);
  } else if (w.dailyCount > 0) {
    snprintf(buf, sizeof(buf), "H%.0f L%.0f%s Rain %.1f%s", toDisplayTemp(w.daily[0].tempMax), toDisplayTemp(w.daily[0].tempMin), tempUnitSymbol(), toDisplayPrecip(w.daily[0].precipSum), precipUnitSymbol());
    drawScroll(4, 61, 120, buf);
  }
}

// temperature: 24 hourly bars, high/low labels, and hour marks.
void FluxieUI::drawTemperatureGraph() {
  drawHeader("Temperature");
  const FluxieWeatherData& w = weather->get();

  if (w.hourlyCount < 2) {
    display->gfx().drawStr(4, 30, "Need more data");
    return;
  }

  float minT = w.hourly[0].temp;
  float maxT = w.hourly[0].temp;
  for (uint8_t i = 1; i < w.hourlyCount; i++) {
    if (w.hourly[i].temp < minT) minT = w.hourly[i].temp;
    if (w.hourly[i].temp > maxT) maxT = w.hourly[i].temp;
  }
  float range = maxT - minT;
  if (range < 1.0f) range = 1.0f;
  float padding = range * 0.1f;
  minT -= padding;
  maxT += padding;
  range = maxT - minT;

  const int graphLeft = 24;
  const int graphRight = 126;
  const int graphWidth = graphRight - graphLeft;
  const int graphTop = 20;
  const int graphBottom = 52;
  const int graphHeight = graphBottom - graphTop;
  const int slotWidth = graphWidth / 24;

  display->gfx().drawHLine(graphLeft, graphBottom, graphWidth);

  for (uint8_t i = 0; i < w.hourlyCount; i++) {
    int x = graphLeft + i * slotWidth;
    float normalized = (w.hourly[i].temp - minT) / range;
    if (normalized < 0.0f) normalized = 0.0f;
    if (normalized > 1.0f) normalized = 1.0f;
    int barH = (int)(normalized * (float)graphHeight);
    if (barH < 1) barH = 1;
    display->gfx().drawBox(x, graphBottom - barH, slotWidth - 1, barH);
  }

  char yBuf[8];
  snprintf(yBuf, sizeof(yBuf), "%.0f%s", toDisplayTemp(maxT), tempUnitSymbol());
  display->gfx().drawStr(0, graphTop, yBuf);
  snprintf(yBuf, sizeof(yBuf), "%.0f%s", toDisplayTemp(minT), tempUnitSymbol());
  display->gfx().drawStr(0, graphBottom, yBuf);

  for (uint8_t i = 0; i < w.hourlyCount; i += 4) {
    int x = graphLeft + i * slotWidth;
    char hBuf[4];
    snprintf(hBuf, sizeof(hBuf), "%02d", w.hourly[i].hour);
    display->gfx().drawStr(x, 63, hBuf);
  }
}

// precipitation: one bar per hour, using the selected rain units for the scale.
void FluxieUI::drawPrecipitationGraph() {
  drawHeader("24h precipitation");
  const FluxieWeatherData& w = weather->get();
  if (w.hourlyCount == 0) {
    display->gfx().drawStr(4, 32, "No hourly data");
    return;
  }

  float maxAmount = 0;
  for (uint8_t i = 0; i < w.hourlyCount; i++) {
    if (!w.hourly[i].precipValid) {
      display->gfx().drawStr(4, 32, "Precip. unavailable");
      return;
    }
    if (w.hourly[i].precipAmount > maxAmount) maxAmount = w.hourly[i].precipAmount;
  }

  char buf[32];
  if (maxAmount == 0) {
    display->gfx().drawStr(4, 24, "No precipitation");
  } else {
    snprintf(buf, sizeof(buf), "Max: %.*f %s", useInches ? 3 : 1, toDisplayPrecip(maxAmount), precipUnitSymbol());
    display->gfx().drawStr(4, 24, buf);
  }
  display->gfx().drawHLine(4, 52, 120);
  for (uint8_t i = 0; i < w.hourlyCount; i++) {
    const int x = 4 + i * 5;
    if (w.hourly[i].precipAmount > 0) {
      int height = w.hourly[i].precipAmount / maxAmount * 22;
      if (height < 1) height = 1;
      display->gfx().drawBox(x, 52 - height, 4, height);
    }
    if (i % 4 == 0) {
      snprintf(buf, sizeof(buf), "%02d", w.hourly[i].hour);
      display->gfx().drawStr(x, 63, buf);
    }
  }
}

// forecast: horizontal day cards. a sliding frame selects the icon and high/low.
void FluxieUI::drawForecast() {
  drawWeatherHeader("Forecast");
  const FluxieWeatherData& w = weather->get();
  if (w.dailyCount == 0) {
    forecastAnimating = false;
    display->gfx().drawStr(4, 32, "No forecast data");
    return;
  }
  if (weatherDailyIndex >= w.dailyCount) weatherDailyIndex = w.dailyCount - 1;

  constexpr int CARD_WIDTH = 42;
  const int maxScroll = max(0, w.dailyCount * CARD_WIDTH - 128);
  // keep the selected day near the middle, except at either end of the strip.
  const int targetScroll = constrain(weatherDailyIndex * CARD_WIDTH - CARD_WIDTH, 0, maxScroll);
  const int targetCursor = weatherDailyIndex * CARD_WIDTH - targetScroll;
  forecastScrollX = constrain(forecastScrollX, 0, maxScroll);
  const int scrollDistance = targetScroll - forecastScrollX;
  const int cursorDistance = targetCursor - forecastCursorX;

  // halve the remaining distance each frame. round up so the last pixel settles.
  if (scrollDistance > 0) forecastScrollX += (scrollDistance + 1) / 2;
  if (scrollDistance < 0) forecastScrollX -= (-scrollDistance + 1) / 2;
  if (cursorDistance > 0) forecastCursorX += (cursorDistance + 1) / 2;
  if (cursorDistance < 0) forecastCursorX -= (-cursorDistance + 1) / 2;
  forecastAnimating = forecastScrollX != targetScroll || forecastCursorX != targetCursor;

  for (uint8_t i = 0; i < w.dailyCount; i++) {
    const int x = i * CARD_WIDTH - forecastScrollX;
    if (x + CARD_WIDTH <= 0 || x >= 128) continue;
    const FluxieDailyForecast& day = w.daily[i];
    // clip partial cards at the screen edges, leaving the title untouched.
    display->gfx().setClipWindow(max(0, x + 1), 14, min(128, x + CARD_WIDTH - 1), 62);
    const char* name = i == 0 ? "Today" : day.dayName;
    display->gfx().drawStr(x + (CARD_WIDTH - display->gfx().getStrWidth(name)) / 2, 22, name);
    if (day.weatherCode != UINT16_MAX) {
      display->gfx().drawXBMP(x + (CARD_WIDTH - 16) / 2, 24, 16, 16, getWeatherIcon(day.weatherCode));
    } else {
      display->gfx().drawStr(x + 15, 35, "--");
    }
    char value[16];
    snprintf(value, sizeof(value), "H %02.0f", toDisplayTemp(day.tempMax));
    display->gfx().drawStr(x + (CARD_WIDTH - display->gfx().getStrWidth(value)) / 2, 49, value);
    snprintf(value, sizeof(value), "L %02.0f", toDisplayTemp(day.tempMin));
    display->gfx().drawStr(x + (CARD_WIDTH - display->gfx().getStrWidth(value)) / 2, 60, value);
    display->gfx().setMaxClipWindow();
  }
  display->gfx().drawFrame(forecastCursorX, 13, CARD_WIDTH, 50);
}

// no weather yet: show the reason and how to retry.
void FluxieUI::drawWeatherError() {
  drawHeader("Weather");
  const char* err = (weather && weather->get().errorMessage[0] != '\0') ? weather->get().errorMessage : "No Weather Data";
  drawScroll(4, 26, 120, err);
  display->gfx().drawStr(4, 40, "Check Wi-Fi / ZIP");
}

// slide snapshots in SSD1306 eight-pixel columns.
void FluxieUI::drawWeatherTransition() {
  uint8_t* buffer = display->gfx().getBufferPtr();
  memcpy(weatherSlideTo, buffer, sizeof(weatherSlideTo));
  weatherSlideX = approach(weatherSlideX, 0);
  const int oldOffset = weatherSlideX - weatherSlideDirection * 128;
  for (int row = 0; row < 8; row++) {
    for (int x = 0; x < 128; x++) {
      const int incoming = x - weatherSlideX;
      const int outgoing = x - oldOffset;
      uint8_t pixels = 0;
      if (incoming >= 0 && incoming < 128) pixels = weatherSlideTo[row * 128 + incoming];
      else if (outgoing >= 0 && outgoing < 128) pixels = weatherSlideFrom[row * 128 + outgoing];
      buffer[row * 128 + x] = pixels;
    }
  }
}

