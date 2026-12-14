#pragma once

#include <stdint.h>

// fluxie hardware

constexpr uint8_t FLUXIE_ENABLE_PIN = 9;

// expander ports, not ESP32 GPIOs.

constexpr uint8_t FLUXIE_PCF8574_ADDR = 0x20;

constexpr uint8_t FLUXIE_PCF_ENC_A = 0;       // rotary encoder A channel
constexpr uint8_t FLUXIE_PCF_ENC_B = 1;       // rotary encoder B channel
constexpr uint8_t FLUXIE_PCF_ENC_SW = 2;      // rotary encoder push button
constexpr uint8_t FLUXIE_PCF_BACK = 3;        // back button
constexpr uint8_t FLUXIE_PCF_CONFIRM = 4;     // confirm button
constexpr uint8_t FLUXIE_PCF_IRQ_PIN = 7;     // expander interrupt, native GPIO

// i2c bus clock for the expander + OLED (fast mode)
constexpr uint32_t FLUXIE_I2C_CLOCK_HZ = 400000;

// input timing (ms)
constexpr uint16_t FLUXIE_BUTTON_DEBOUNCE_MS = 20;
constexpr uint16_t FLUXIE_POLL_INTERVAL_MS = 2;

// display and refresh defaults

constexpr uint8_t FLUXIE_DEFAULT_CONTRAST = 128;
constexpr uint32_t FLUXIE_WEATHER_REFRESH_MS = 15UL * 60UL * 1000UL;
constexpr uint32_t FLUXIE_DISPLAY_TIMEOUT_MS = 60UL * 1000UL;  // screen sleep timeout in ms (0 = never sleep)
