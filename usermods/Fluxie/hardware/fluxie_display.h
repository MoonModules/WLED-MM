#pragma once

#include <Arduino.h>
#include <U8g2lib.h>
#include "wled.h"
#include "fluxie_config.h"
#include "../assets/fluxie_icons.h"

// Controller override: 0 = auto, 1 = SSD1306, 2 = SH1106.
#ifndef FLUXIE_OLED_CONTROLLER
  #define FLUXIE_OLED_CONTROLLER 0
#endif
// Column override: -1 = controller default; SH1106 normally uses 2.
#ifndef FLUXIE_OLED_COLUMN_OFFSET
  #define FLUXIE_OLED_COLUMN_OFFSET -1
#endif
static_assert(FLUXIE_OLED_CONTROLLER >= 0 && FLUXIE_OLED_CONTROLLER <= 2, "Invalid OLED controller");
static_assert(FLUXIE_OLED_COLUMN_OFFSET >= -1 && FLUXIE_OLED_COLUMN_OFFSET <= 4, "Invalid OLED column offset");

class FluxieDisplay {
public:
  void begin() {
    #if defined(HW_PIN_SDA) && defined(HW_PIN_SCL)
    pinManager.joinWire(HW_PIN_SDA, HW_PIN_SCL);
    #else
    pinManager.joinWire();
    #endif

    configureController();
    // keep the bus at one speed before the background sampler starts.
    display.setBusClock(FLUXIE_I2C_CLOCK_HZ);
    display.begin();
    display.getU8x8()->x_offset = columnOffset;
    display.clearBuffer();
    display.sendBuffer();
    frameValid = false;
    isAsleep = false;
  }

  void clear() {
    scrollingText = false;
    display.clearBuffer();
  }

  // skip an absent OLED instead of timing out on every chunk of the frame.
  void send() {
    // skip unchanged frames.
    const uint8_t* frame = display.getBufferPtr();
    if (frameValid && memcmp(frame, lastFrame, sizeof(lastFrame)) == 0) return;
#ifdef ARDUINO_ARCH_ESP32
    if (busFailed && millis() - lastBusAttempt < 1000) return;
    lastBusAttempt = millis();
    const uint16_t previousTimeout = Wire.getTimeOut();
    Wire.setTimeOut(10);
    Wire.beginTransmission(u8x8_GetI2CAddress(display.getU8x8()) >> 1);
    busFailed = Wire.endTransmission() != 0;
    if (!busFailed) {
      sendChangedTiles(frame);
      memcpy(lastFrame, frame, sizeof(lastFrame));
      frameValid = true;
    } else {
      // a reconnect may have reset OLED RAM.
      frameValid = false;
    }
    Wire.setTimeOut(previousTimeout);
#else
    sendChangedTiles(frame);
    memcpy(lastFrame, frame, sizeof(lastFrame));
    frameValid = true;
#endif
  }

  void sleep() {
    if (!isAsleep) {
      display.setPowerSave(1);
      isAsleep = true;
    }
  }

  void wake() {
    if (isAsleep) {
      display.setPowerSave(0);
      isAsleep = false;
    }
  }

  bool sleeping() const {
    return isAsleep;
  }

  void setContrast(uint8_t contrast) {
    display.setContrast(contrast);
  }

  // show the original splash before opening the clock.
  void showSplashScreen(uint16_t durationMs = 3000) {
    display.clearBuffer();
    display.drawXBMP(0, 0, 128, 64, splash_fluxie_128x64);
    display.sendBuffer();
    frameValid = false;
    delay(durationMs);
  }

  // pause, scroll to the end, pause again. clip text to this row.
  void drawScrollingStr(int16_t x, int16_t y, int16_t width, const char* text, uint32_t now, int16_t clipTop = 0, int16_t clipBottom = 64) {
    if (!text || width <= 0) return;
    const int16_t overflow = display.getStrWidth(text) - width;
    int16_t offset = 0;
    if (overflow > 0) {
      scrollingText = true;
      const uint32_t scrollMs = overflow * 1000UL / 28;
      const uint32_t phase = now % (1500 + scrollMs + 1000);
      if (phase >= 1500 + scrollMs) offset = overflow;
      else if (phase >= 1500) offset = (phase - 1500) * overflow / scrollMs;
    }
    const int16_t top = max(clipTop, int16_t(y - display.getAscent()));
    const int16_t bottom = min(clipBottom, int16_t(y - display.getDescent() + 1));
    if (bottom <= top) return;
    display.setClipWindow(x, top, x + width, bottom);
    display.drawStr(x - offset, y, text);
    display.setMaxClipWindow();
  }

  bool scrolling() const { return scrollingText; }

  U8G2& gfx() {
    return display;
  }

private:
  // Probe the status byte as in ss_oled; signatures are heuristic, not IDs.
  // https://github.com/bitbank2/ss_oled/blob/master/src/ss_oled.cpp
  int readStatus() {
    Wire.beginTransmission(0x3c);
    Wire.write(uint8_t(0x00));
    if (Wire.endTransmission(false) != 0) return -1;
    if (Wire.requestFrom(uint8_t(0x3c), uint8_t(1)) != 1) return -1;
    return Wire.read();
  }

  // Select U8g2's matching initialization and tile writer.
  void configureController() {
    const int first = readStatus();
    const int second = readStatus();
    const bool stable = first >= 0 && first == second;
    const uint8_t signature = stable ? uint8_t(first) & 0x0f : 0xff;
    const char* detected = signature == 8 ? "SH1106" :
                           (signature == 3 || signature == 6 ? "SSD1306" : "unknown");
    const bool sh1106 = FLUXIE_OLED_CONTROLLER == 2 ||
                        (FLUXIE_OLED_CONTROLLER == 0 && signature == 8);
    if (sh1106) {
      u8g2_Setup_sh1106_i2c_128x64_noname_f(display.getU8g2(), U8G2_R0,
          u8x8_byte_arduino_hw_i2c, u8x8_gpio_and_delay_arduino);
      u8x8_SetPin(display.getU8x8(), U8X8_PIN_RESET, U8X8_PIN_NONE);
    }
    columnOffset = FLUXIE_OLED_COLUMN_OFFSET < 0 ? (sh1106 ? 2 : 0) : FLUXIE_OLED_COLUMN_OFFSET;
    USER_PRINTF("Fluxie OLED: probe=%d (0x%02X), repeat=%d (0x%02X), detected=%s, selected=%s, addressing=%s, offset=%u\n",
                first, first & 0xff, second, second & 0xff, detected, sh1106 ? "SH1106" : "SSD1306",
                sh1106 ? "page" : "horizontal", columnOffset);
  }

  // send changed tile spans or a full frame.
  void sendChangedTiles(const uint8_t* frame) {
    if (!frameValid) {
      display.sendBuffer();
      return;
    }
    constexpr uint8_t PAGE_COUNT = 8;
    constexpr uint8_t TILES_PER_PAGE = 16;
    constexpr uint8_t TILE_BYTES = 8;
    struct Span { uint8_t first; uint8_t count; };
    Span spans[PAGE_COUNT] = {};
    uint16_t changedSpanTiles = 0;
    for (uint8_t page = 0; page < PAGE_COUNT; page++) {
      uint8_t first = TILES_PER_PAGE;
      uint8_t last = 0;
      for (uint8_t tile = 0; tile < TILES_PER_PAGE; tile++) {
        const size_t offset = size_t(page) * 128 + tile * TILE_BYTES;
        if (memcmp(frame + offset, lastFrame + offset, TILE_BYTES) == 0) continue;
        if (first == TILES_PER_PAGE) first = tile;
        last = tile;
      }
      if (first < TILES_PER_PAGE) {
        spans[page] = {first, uint8_t(last - first + 1)};
        changedSpanTiles += spans[page].count;
      }
    }
    // use a full transfer when most pages changed.
    if (changedSpanTiles >= 112) {
      display.sendBuffer();
      return;
    }
    for (uint8_t page = 0; page < PAGE_COUNT; page++) {
      if (spans[page].count) display.updateDisplayArea(spans[page].first, page, spans[page].count, 1);
    }
  }

  U8G2_SSD1306_128X64_NONAME_F_HW_I2C display{
    U8G2_R0,
    U8X8_PIN_NONE
  };

  uint8_t lastFrame[1024] = {};
  uint8_t columnOffset = 0;
  bool frameValid = false;
  bool busFailed = false;
  uint32_t lastBusAttempt = 0;
  bool isAsleep = false;
  bool scrollingText = false;
};
