#pragma once

// re-entering the root aligns the visual wheel with the preserved logical row.
void FluxieUI::resetOrbit() {
  orbitPosition.reset(float(menu.selection()));
  orbitEntry.reset(1);
}

// interpolate between successive root angles without reversing at the wrap.
float FluxieUI::orbitAngle(float position) {
  const int count = FluxieMenu::rootItemCount();
  const int slot = int(floorf(position));
  int turn = slot / count;
  int index = slot % count;
  if (index < 0) { index += count; turn--; }
  const float start = FluxieMenu::rootAngle(index) + turn * 6.2831853f;
  const float end = index + 1 < count ? FluxieMenu::rootAngle(index + 1) + turn * 6.2831853f
                                      : FluxieMenu::rootAngle(0) + (turn + 1) * 6.2831853f;
  return start + (end - start) * (position - slot);
}

// move the camera around a fixed wheel; spokes retain their world direction.
void FluxieUI::drawOrbit() {
  U8G2& g = display->gfx();
  const float position = orbitPosition.value(millis());
  const int count = menu.itemCount();
  const float cameraAngle = orbitAngle(position);
  constexpr float radius = CLOCK_RADIUS;
  const float entry = orbitEntry.value(millis());
  float homeX, homeY;
  clockCenter(homeX, homeY);
  const float targetX = 64.0f - (radius + 28.0f) * cosf(cameraAngle);
  const float targetY = 32.0f - (radius + 10.0f) * sinf(cameraAngle);
  const float centerX = homeX + entry * (targetX - homeX);
  const float centerY = homeY + entry * (targetY - homeY);
  // the home clock digits stay centered, then travel with the wheel into the menu.
  const int textX = int(64.0f + entry * (targetX - 64.0f));
  const int textY = int(32.0f + entry * (targetY - 32.0f));
  drawClockFace(int(centerX), int(centerY), textX, textY);
  for (int i = 0; i < count; i++) {
    const float angle = FluxieMenu::rootAngle(i);
    const float cs = cosf(angle), sn = sinf(angle);
    const int iconX = int(centerX + radius * cs), iconY = int(centerY + radius * sn);
    const int badgeRadius = i == menu.selection() ? 14 : 12;
    const int clearRadius = badgeRadius + clockDigitBorder;
    if (iconX >= clearRadius && iconX < 128 - clearRadius &&
        iconY >= clearRadius && iconY < 64 - clearRadius)
      drawOrbitIcon(FluxieMenu::rootIcon(i), iconX, iconY, badgeRadius);
    // center the label on the outward spoke while keeping its whole box clear of the badge.
    g.setFont(u8g2_font_helvB10_tf);
    g.setFontMode(1);
    const char* label = FluxieMenu::label(FluxieMenuPage::ROOT, i);
    const int width = g.getStrWidth(label);
    const int ascent = g.getAscent(), descent = g.getDescent();
    const float halfWidth = width * 0.5f;
    const float halfHeight = (ascent - descent) * 0.5f;
    // find the nearest position that clears the node and rim.
    const float nodeClearance = clearRadius + 4.0f;
    const float rimClearance = radius + 3.0f;
    float near = 0.0f, far = nodeClearance + halfWidth + halfHeight + 4.0f;
    for (uint8_t step = 0; step < 10; step++) {
      const float distance = (near + far) * 0.5f;
      const float dx = distance * cs, dy = distance * sn;
      const float nodeX = max(0.0f, fabsf(dx) - halfWidth);
      const float nodeY = max(0.0f, fabsf(dy) - halfHeight);
      const float rimX = max(0.0f, fabsf(iconX - int(centerX) + dx) - halfWidth);
      const float rimY = max(0.0f, fabsf(iconY - int(centerY) + dy) - halfHeight);
      if (nodeX * nodeX + nodeY * nodeY < nodeClearance * nodeClearance ||
          rimX * rimX + rimY * rimY < rimClearance * rimClearance) near = distance;
      else far = distance;
    }
    const float distance = far;
    int x = int(roundf(iconX + distance * cs - halfWidth));
    const int y = int(roundf(iconY + distance * sn + (ascent + descent) * 0.5f));
    // draw visible glyphs separately while labels move across the screen edge.
    for (const char* c = label; *c; c++) {
      const char glyph[] = {*c, 0};
      if (x >= 0 && x < 128 && y >= 0 && y < 76) g.drawGlyph(x, y, *c);
      x += g.getStrWidth(glyph);
    }
    g.setFontMode(0);
    g.setFont(u8g2_font_6x10_tf);
  }
}

// snapshot the last displayed frame; input and destination state stay immediate.
void FluxieUI::startScreenSlide(float angle, uint32_t durationMs) {
  memcpy(slideFrom, display->gfx().getBufferPtr(), sizeof(slideFrom));
  slideAngle = angle;
  screenSlide.reset(0);
  screenSlide.animateTo(1, millis(), durationMs);
  slidePending = true;
}

// move along the selected world-space spoke, revealing the destination ahead.
void FluxieUI::drawScreenSlide() {
  const uint32_t now = millis();
  const float remaining = 1.0f - screenSlide.value(now);
  const int travelX = int(128 * cosf(slideAngle));
  const int travelY = int(64 * sinf(slideAngle));
  const int dx = int(travelX * remaining), dy = int(travelY * remaining);
  const int oldX = dx - travelX, oldY = dy - travelY;
  uint8_t* buffer = display->gfx().getBufferPtr();
  // weather composition has finished for this frame; its scratch buffer can be reused.
  memcpy(weatherSlideTo, buffer, sizeof(weatherSlideTo));
  memset(buffer, 0, sizeof(slideFrom));
  for (int y = 0; y < 64; y++) {
    for (int x = 0; x < 128; x++) {
      int sourceX = x - dx, sourceY = y - dy;
      const uint8_t* source = weatherSlideTo;
      if (sourceX < 0 || sourceX >= 128 || sourceY < 0 || sourceY >= 64) {
        sourceX = x - oldX; sourceY = y - oldY; source = slideFrom;
      }
      if (sourceX >= 0 && sourceX < 128 && sourceY >= 0 && sourceY < 64 &&
          (source[(sourceY / 8) * 128 + sourceX] & (1 << (sourceY % 8))))
        buffer[(y / 8) * 128 + x] |= 1 << (y % 8);
    }
  }
  slidePending = screenSlide.active(now);
}

// center each badge on the rim; weather uses the same live icon as the forecast.
void FluxieUI::drawOrbitIcon(FluxieMenuIcon icon, int x, int y, int badgeRadius) {
  U8G2& g = display->gfx();
  g.setDrawColor(0);
  g.drawDisc(x, y, badgeRadius + clockDigitBorder);
  g.setDrawColor(1);
  g.drawCircle(x, y, badgeRadius);
  g.drawCircle(x, y, badgeRadius - 1);
  switch (icon) {
    case FluxieMenuIcon::Weather:
      if (weather && weather->get().valid && weather->get().weatherCodeValid) {
        const uint8_t* bitmap = getWeatherIcon(weather->get().weatherCode);
        int left = 16, right = -1, top = 16, bottom = -1;
        // some weather bitmaps have uneven empty margins; center their visible pixels.
        for (int py = 0; py < 16; py++) {
          for (int px = 0; px < 16; px++) {
            if (!(pgm_read_byte(bitmap + py * 2 + px / 8) & (1 << (px % 8)))) continue;
            if (px < left) left = px;
            if (px > right) right = px;
            if (py < top) top = py;
            if (py > bottom) bottom = py;
          }
        }
        if (right >= 0) g.drawXBMP(x - (left + right + 1) / 2, y - (top + bottom + 1) / 2, 16, 16, bitmap);
      } else {
        g.setFont(u8g2_font_helvB12_tf);
        g.drawStr(x - 4, y + 6, "?");
        g.setFont(u8g2_font_6x10_tf);
      }
      break;
    case FluxieMenuIcon::Light: // light bulb
      g.drawCircle(x, y - 2, 6);
      g.drawVLine(x - 3, y + 3, 4); g.drawVLine(x + 3, y + 3, 4);
      g.drawHLine(x - 3, y + 7, 7); g.drawHLine(x - 2, y + 9, 5);
      break;
    case FluxieMenuIcon::Settings: // adjustment sliders
      g.drawHLine(x - 8, y - 5, 17); g.drawHLine(x - 8, y, 17); g.drawHLine(x - 8, y + 5, 17);
      g.drawVLine(x - 3, y - 7, 5); g.drawVLine(x + 3, y - 2, 5); g.drawVLine(x - 1, y + 3, 5);
      break;
    case FluxieMenuIcon::Display:
      g.drawFrame(x - 8, y - 6, 17, 12);
      g.drawVLine(x, y + 6, 3);
      g.drawHLine(x - 4, y + 9, 9);
      break;
    case FluxieMenuIcon::Clock: {
      g.drawCircle(x, y, 8);
      if (toki.getTimeSource() != TOKI_TS_NONE) {
        constexpr float tau = 6.2831853f;
        const float minuteAngle = minute(localTime) * (tau / 60.0f);
        const float hourAngle = (hour(localTime) % 12 + minute(localTime) / 60.0f) * (tau / 12.0f);
        g.drawLine(x, y, x + int(roundf(6 * sinf(minuteAngle))), y - int(roundf(6 * cosf(minuteAngle))));
        g.drawLine(x, y, x + int(roundf(4 * sinf(hourAngle))), y - int(roundf(4 * cosf(hourAngle))));
      }
      break;
    }
    case FluxieMenuIcon::Panes:
      for (int row = 0; row < 4; row++) g.drawHLine(x - 7, y - 6 + row * 4, 15);
      break;
    case FluxieMenuIcon::Connect: // Wi-Fi signal
      g.drawLine(x - 8, y - 4, x - 4, y - 7); g.drawLine(x - 4, y - 7, x + 4, y - 7);
      g.drawLine(x + 4, y - 7, x + 8, y - 4);
      g.drawLine(x - 5, y, x - 2, y - 2); g.drawLine(x - 2, y - 2, x + 2, y - 2);
      g.drawLine(x + 2, y - 2, x + 5, y);
      g.drawDisc(x, y + 5, 2);
      break;
    case FluxieMenuIcon::Extras:
      g.drawHLine(x - 7, y, 15);
      g.drawVLine(x, y - 7, 15);
      break;
    case FluxieMenuIcon::Help:
    case FluxieMenuIcon::None:
      g.setFont(u8g2_font_helvB12_tf);
      g.drawStr(x - 4, y + 6, "?");
      g.setFont(u8g2_font_6x10_tf);
      break;
  }
}
