#pragma once

#include "wled.h"
#include "fluxie_config.h"
#ifdef ARDUINO_ARCH_ESP32
#include <atomic>
#include <esp32-hal-i2c.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#endif

enum class FluxieInputEvent : uint8_t {
  NONE,
  ENCODER_LEFT,
  ENCODER_RIGHT,
  ENCODER_PRESS,
  CONFIRM_PRESS,
  BACK_PRESS
};

class FluxieInput {
public:
  void begin() {
    pinManager.joinWire();
    Wire.setClock(FLUXIE_I2C_CLOCK_HZ);
    // high releases these quasi-bidirectional pins so they can be inputs.
    Wire.beginTransmission(FLUXIE_PCF8574_ADDR);
    Wire.write(0xFF);
    Wire.endTransmission();
    pinMode(FLUXIE_PCF_IRQ_PIN, INPUT_PULLUP);
    uint8_t pins;
    if (readPins(pins)) lastEncoderState = encoderState(pins);

  }

  // the main loop only samples when the task could not start.
  void update() {
#ifdef ARDUINO_ARCH_ESP32
    // setup for all usermods is finished by the first loop iteration.
    if (!taskStartAttempted) {
      taskStartAttempted = true;
      startSampling();
    }
    if (task) return;
#endif
    const uint32_t now = millis();
    if (digitalRead(FLUXIE_PCF_IRQ_PIN) != LOW && now - lastPoll < FLUXIE_POLL_INTERVAL_MS) return;
    lastPoll = now;
    samplePins();
  }

  FluxieInputEvent getEvent() {
#ifdef ARDUINO_ARCH_ESP32
    if (events) {
      FluxieInputEvent result;
      return xQueueReceive(events, &result, 0) == pdTRUE ? result : FluxieInputEvent::NONE;
    }
#endif
    const FluxieInputEvent result = event;
    event = FluxieInputEvent::NONE;
    return result;
  }

  uint32_t droppedEvents() const {
#ifdef ARDUINO_ARCH_ESP32
    return queueDrops.load(std::memory_order_relaxed);
#else
    return 0;
#endif
  }

private:
  struct Button {
    bool raw = false;
    bool pressed = false;
    uint32_t changed = 0;
  };
  Button encoderButton, backButton, confirmButton;
  FluxieInputEvent event = FluxieInputEvent::NONE;
  uint32_t lastPoll = 0;
  uint8_t lastEncoderState = 3;
  int8_t encoderSteps = 0;

#ifdef ARDUINO_ARCH_ESP32
  bool taskStartAttempted = false;
  TaskHandle_t task = nullptr;
  QueueHandle_t events = nullptr;
  std::atomic<uint32_t> queueDrops{0};

  // allocate once, after startup. if memory is tight, keep the polling fallback.
  void startSampling() {
    events = xQueueCreate(128, sizeof(FluxieInputEvent));
    if (events && xTaskCreate(sampleTask, "Fluxie input", 3072, this, 2, &task) == pdPASS) {
      attachInterruptArg(digitalPinToInterrupt(FLUXIE_PCF_IRQ_PIN), pcfIrqISR, this, FALLING);
      return;
    }
    if (events) vQueueDelete(events);
    events = nullptr;
    task = nullptr;
    DEBUG_PRINTLN(F("[Fluxie] input task unavailable; using loop polling"));
  }

  // the ISR only wakes the sampler. I2C stays in task context.
  static void IRAM_ATTR pcfIrqISR(void* arg) {
    auto* input = static_cast<FluxieInput*>(arg);
    BaseType_t wake = pdFALSE;
    vTaskNotifyGiveFromISR(input->task, &wake);
    if (wake) portYIELD_FROM_ISR();
  }

  // above the Arduino loop's priority, below Wi-Fi. always let the idle task run.
  static void sampleTask(void* arg) {
    auto* input = static_cast<FluxieInput*>(arg);
    for (;;) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(FLUXIE_POLL_INTERVAL_MS));
      input->samplePins();
      delay(1);
    }
  }
#endif

  // only the sampler owns decoder and button state. the UI receives queued events.
  void samplePins() {
    uint8_t pins;
    if (!readPins(pins)) return;
    const uint32_t now = millis();
    updateEncoder(encoderState(pins));
    updateButton(encoderButton, !(pins & (1 << FLUXIE_PCF_ENC_SW)), now, FluxieInputEvent::ENCODER_PRESS);
    updateButton(backButton, !(pins & (1 << FLUXIE_PCF_BACK)), now, FluxieInputEvent::BACK_PRESS);
    updateButton(confirmButton, !(pins & (1 << FLUXIE_PCF_CONFIRM)), now, FluxieInputEvent::CONFIRM_PRESS);
  }

  static uint8_t encoderState(uint8_t pins) {
    return ((pins >> FLUXIE_PCF_ENC_A) & 1) | (((pins >> FLUXIE_PCF_ENC_B) & 1) << 1);
  }

  bool readPins(uint8_t& pins) {
#ifdef ARDUINO_ARCH_ESP32
    // share ESP-IDF's I2C transaction lock; keep the receive byte private.
    // https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32c3/api-reference/peripherals/i2c.html
    size_t received = 0;
    return i2cRead(0, FLUXIE_PCF8574_ADDR, &pins, 1, 10, &received) == ESP_OK && received == 1;
#else
    if (Wire.requestFrom(FLUXIE_PCF8574_ADDR, uint8_t(1)) != 1) return false;
    pins = Wire.read();
    return true;
#endif
  }

  // four quadrature steps make one click. keep partial progress across missed samples.
  void updateEncoder(uint8_t state) {
    static const int8_t steps[] = {
       0, -1,  1,  0,
       1,  0,  0, -1,
      -1,  0,  0,  1,
       0,  1, -1,  0
    };
    if (state == lastEncoderState) return;
    const int8_t step = steps[(lastEncoderState << 2) | state];
    lastEncoderState = state;
    if (step == 0) return;
    encoderSteps -= step;
    if (encoderSteps >= 4 || encoderSteps <= -4) {
      emit(encoderSteps > 0 ? FluxieInputEvent::ENCODER_RIGHT : FluxieInputEvent::ENCODER_LEFT);
      encoderSteps = 0;
    }
  }

  // one event per press, after the contacts settle. holding does nothing extra.
  void updateButton(Button& button, bool pressed, uint32_t now, FluxieInputEvent press) {
    if (pressed != button.raw) {
      button.raw = pressed;
      button.changed = now;
    }
    if (pressed == button.pressed || now - button.changed < FLUXIE_BUTTON_DEBOUNCE_MS) return;
    button.pressed = pressed;
    if (pressed) emit(press);
  }

  void emit(FluxieInputEvent next) {
#ifdef ARDUINO_ARCH_ESP32
    if (events) {
      // never block sampling when the UI falls behind. expose overflow in /json/info.
      if (xQueueSend(events, &next, 0) != pdTRUE) queueDrops.fetch_add(1, std::memory_order_relaxed);
      return;
    }
#endif
    if (event == FluxieInputEvent::NONE) event = next;
  }
};
