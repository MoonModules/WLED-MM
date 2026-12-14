#pragma once

#ifdef ARDUINO_ARCH_ESP32
#include <lwip/netdb.h>
#endif

// owned by the weather task. the UI never touches its socket or parser.
class FluxieWeatherRequest {
public:
  void cancel() { client.stop(); state = State::IDLE; payload = ""; }
  uint32_t version = 0;
  void loop();
  void refresh() { refreshPending = true; }
  void setZipCode(const char* zip);
  void setCoordinates(float lat, float lon);
  const char* getZipCode() const { return zipCode; }
  const FluxieWeatherData& get() const { return data; }
  float getLatitude() const { return latitude; }
  float getLongitude() const { return longitude; }

private:
  enum class State : uint8_t { IDLE, HEADERS, BODY };
  static constexpr size_t MAX_RESPONSE = 8192;
  static constexpr uint32_t RETRY_MS = 60000;

  FluxieWeatherData data;
  WiFiClient client;
  State state = State::IDLE;
  bool geocoding = false;
  bool airQuality = false;
  bool airQualityPending = false;
  bool needGeocode = false;
  bool refreshPending = true;
  bool firstHeader = true;
  bool hasAttempted = false;
  uint32_t lastAttempt = 0;
  uint32_t requestStarted = 0;
  char zipCode[16] = {0};
  float latitude = 51.5074f;
  float longitude = -0.1278f;
  String payload;
  char headerLine[96] = {0};
  uint8_t headerLength = 0;

  void startRequest();
  void readResponse();
  void finishResponse();
  void fail(const char* message);
  bool parseForecast(JsonDocument& doc);
  bool parseAirQuality(JsonDocument& doc);
  static const char* weatherDescription(uint16_t code);
  static bool encodeQuery(const char* value, char* output, size_t size);
};

#include "fluxie_weather_parse.h"
#include "fluxie_weather_client.h"
