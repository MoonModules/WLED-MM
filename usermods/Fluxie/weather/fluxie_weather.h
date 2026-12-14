#pragma once

#include "wled.h"
#include "../hardware/fluxie_config.h"
#ifdef ARDUINO_ARCH_ESP32
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#endif


struct FluxieHourlyForecast {
  uint8_t hour = 0;
  float temp = 0;
  float precipAmount = 0; // mm during this hour
  bool precipValid = false; // missing data is different from dry weather
};

struct FluxieDailyForecast {
  char dayName[4] = "Day";
  uint16_t weatherCode = UINT16_MAX;
  float tempMax = 0;
  float tempMin = 0;
  float precipSum = 0; // mm
};

struct FluxieWeatherData {
  bool valid = false;
  char errorMessage[64] = {0};
  char locationName[32] = {0};
  char description[24] = {0};
  float temperature = 0;
  float feelsLike = 0;
  float windSpeed = 0; // km/h
  bool windSpeedValid = false;
  uint16_t airQualityIndex = 0; // US AQI
  bool airQualityValid = false;
  char airQualityError[48] = {0};
  uint8_t humidity = 0;
  uint16_t weatherCode = 0;
  bool weatherCodeValid = false;
  bool isDay = true;
  bool dayValid = false;
  FluxieHourlyForecast hourly[24];
  uint8_t hourlyCount = 0;
  FluxieDailyForecast daily[7];
  uint8_t dailyCount = 0;
  uint32_t updated = 0;
};

#include "fluxie_weather_request.h"

class FluxieWeather {
public:
  void begin() { refreshPending = true; }
  void loop(bool enabled = true);
  void refresh() { refreshPending = true; }
  void setZipCode(const char* zip);
  void setCoordinates(float lat, float lon);
  const char* getZipCode() const { return zipCode; }
  const FluxieWeatherData& get() const { return data; }
  float getLatitude() const { return latitude; }
  float getLongitude() const { return longitude; }

private:
  // the main loop owns settings and the visible snapshot.
  FluxieWeatherData data;
  char zipCode[16] = {0};
  float latitude = 51.5074f;
  float longitude = -0.1278f;
  uint32_t generation = 0;
  bool refreshPending = true;
  bool wasEnabled = false;
  bool startAttempted = false;
  FluxieWeatherRequest request;

#ifdef ARDUINO_ARCH_ESP32
  struct Request {
    char zip[16];
    float latitude, longitude;
    uint32_t generation;
    bool enabled;
  };
  struct Result {
    FluxieWeatherData data;
    float latitude, longitude;
    uint32_t generation;
  };
  QueueHandle_t requests = nullptr;
  QueueHandle_t results = nullptr;
  TaskHandle_t task = nullptr;
  void startWorker();
  static void runWorker(void* arg);
#endif
};

#include "fluxie_weather_worker.h"
