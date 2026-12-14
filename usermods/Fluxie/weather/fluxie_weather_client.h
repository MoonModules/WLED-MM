#pragma once

// a failed request waits a minute. a good forecast lasts fifteen.
void FluxieWeatherRequest::loop() {
  if (state != State::IDLE) {
    readResponse();
    return;
  }
  const uint32_t interval = data.errorMessage[0] ? RETRY_MS : FLUXIE_WEATHER_REFRESH_MS;
  const uint32_t elapsed = millis() - lastAttempt;
  // even repeated refresh presses wait after a failure.
  const uint32_t minimumWait = data.errorMessage[0] ? RETRY_MS : 1000;
  if (WiFi.status() == WL_CONNECTED && (!hasAttempted || elapsed >= minimumWait) &&
      (refreshPending || elapsed >= interval)) {
    startRequest();
  }
}

// changing location cancels the old request so it cannot overwrite the new one.
void FluxieWeatherRequest::setZipCode(const char* zip) {
  if (!zip || !zip[0] || strncmp(zipCode, zip, sizeof(zipCode)) == 0) return;
  client.stop();
  state = State::IDLE;
  strlcpy(zipCode, zip, sizeof(zipCode));
  needGeocode = true;
  refreshPending = true;
  data = FluxieWeatherData();
  hasAttempted = false;
}

void FluxieWeatherRequest::setCoordinates(float lat, float lon) {
  if (!isfinite(lat) || !isfinite(lon) || lat < -90 || lat > 90 || lon < -180 || lon > 180) return;
  if (!zipCode[0] && lat == latitude && lon == longitude) return;
  client.stop();
  state = State::IDLE;
  zipCode[0] = '\0';
  latitude = lat;
  longitude = lon;
  needGeocode = false;
  refreshPending = true;
  data = FluxieWeatherData();
  hasAttempted = false;
}

// geocoding and forecasts share one connection and one response buffer.
void FluxieWeatherRequest::startRequest() {
  refreshPending = false;
  lastAttempt = millis();
  hasAttempted = true;
  geocoding = needGeocode;
  airQuality = !geocoding && airQualityPending;
  const char* host = geocoding ? "geocoding-api.open-meteo.com" :
                     airQuality ? "air-quality-api.open-meteo.com" : "api.open-meteo.com";
  char path[512];
  if (geocoding) {
    char encodedZip[sizeof(zipCode) * 3];
    if (!encodeQuery(zipCode, encodedZip, sizeof(encodedZip))) {
      fail("Invalid ZIP code");
      return;
    }
    snprintf(path, sizeof(path), "/v1/search?name=%s&count=1&language=en&format=json", encodedZip);
  } else if (airQuality) {
    snprintf(path, sizeof(path),
      "/v1/air-quality?latitude=%.4f&longitude=%.4f&current=us_aqi&timezone=auto", latitude, longitude);
  } else {
    snprintf(path, sizeof(path),
      "/v1/forecast?latitude=%.4f&longitude=%.4f"
      "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code,is_day"
      "&hourly=temperature_2m,precipitation"
      "&daily=temperature_2m_max,temperature_2m_min,precipitation_sum,weather_code"
      "&forecast_hours=24&forecast_days=7&timezone=auto", latitude, longitude);
  }

  client.stop();
  payload = "";
  if (!payload.reserve(MAX_RESPONSE)) {
    fail("Not enough memory");
    return;
  }
#ifdef ARDUINO_ARCH_ESP32
  // use a per-call DNS result, outside Arduino's shared hostname lookup state.
  addrinfo hints = {};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* resolved = nullptr;
  if (getaddrinfo(host, nullptr, &hints, &resolved) != 0 || !resolved) {
    fail("Weather DNS failed");
    return;
  }
  const IPAddress address(reinterpret_cast<sockaddr_in*>(resolved->ai_addr)->sin_addr.s_addr);
  freeaddrinfo(resolved);
  const bool connected = client.connect(address, 80, 1000);
#else
  const bool connected = client.connect(host, 80, 1000);
#endif
  if (!connected) {
    fail("Weather connection failed");
    return;
  }

  // send the small request in one write and check for a short send.
  char message[640];
  const int length = snprintf(message, sizeof(message),
    "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", path, host);
  if (length < 0 || size_t(length) >= sizeof(message) ||
      client.write(reinterpret_cast<const uint8_t*>(message), length) != size_t(length)) {
    fail("Weather send failed");
    return;
  }
  requestStarted = millis();
  headerLength = 0;
  firstHeader = true;
  state = State::HEADERS;
}

// read a little per loop so the encoder and LEDs still get time.
void FluxieWeatherRequest::readResponse() {
  if (WiFi.status() != WL_CONNECTED) {
    fail("Wi-Fi disconnected");
    return;
  }
  if (millis() - requestStarted >= 8000) {
    fail("Weather request timed out");
    return;
  }

  for (uint16_t bytes = 0; bytes < 512 && client.available(); bytes++) {
    const char c = client.read();
    if (state == State::BODY) {
      if (payload.length() >= MAX_RESPONSE || !payload.concat(c)) {
        fail("Weather response too large");
        return;
      }
      continue;
    }

    if (c == '\r') continue;
    if (c != '\n') {
      if (headerLength < sizeof(headerLine) - 1) headerLine[headerLength++] = c;
      continue;
    }

    headerLine[headerLength] = '\0';
    if (firstHeader) {
      if (strncmp(headerLine, "HTTP/1.", 7) != 0 || headerLength < 12 || strncmp(headerLine + 9, "200", 3) != 0) {
        fail("Weather server error");
        return;
      }
      firstHeader = false;
    } else if (headerLength == 0) {
      state = State::BODY;
    } else if (strncasecmp(headerLine, "Transfer-Encoding:", 18) == 0) {
      fail("Unsupported weather encoding");
      return;
    }
    headerLength = 0;
  }

  if (!client.connected() && !client.available()) {
    if (state == State::BODY) finishResponse();
    else fail("Incomplete weather response");
  }
}

// parse just the fields we use. keep the old forecast if anything fails.
void FluxieWeatherRequest::finishResponse() {
  client.stop();
  state = State::IDLE;
  StaticJsonDocument<512> filter;
  if (geocoding) {
    filter["results"][0]["latitude"] = true;
    filter["results"][0]["longitude"] = true;
    filter["results"][0]["name"] = true;
  } else if (airQuality) {
    filter["current"]["us_aqi"] = true;
  } else {
    filter["current"]["temperature_2m"] = true;
    filter["current"]["apparent_temperature"] = true;
    filter["current"]["relative_humidity_2m"] = true;
    filter["current"]["wind_speed_10m"] = true;
    filter["current"]["weather_code"] = true;
    filter["current"]["is_day"] = true;
    filter["hourly"]["time"] = true;
    filter["hourly"]["temperature_2m"] = true;
    filter["hourly"]["precipitation"] = true;
    filter["daily"]["time"] = true;
    filter["daily"]["temperature_2m_max"] = true;
    filter["daily"]["temperature_2m_min"] = true;
    filter["daily"]["precipitation_sum"] = true;
    filter["daily"]["weather_code"] = true;
  }
  DynamicJsonDocument doc(geocoding || airQuality ? 1024 : 6144);
  const DeserializationError error = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  payload = "";
  if (error) {
    fail("Invalid weather response");
    return;
  }

  if (!geocoding) {
    if (airQuality) {
      airQualityPending = false;
      if (!parseAirQuality(doc)) {
        fail("Air quality data missing");
        return;
      }
    } else {
      if (!parseForecast(doc)) {
        fail("Weather data missing");
        return;
      }
      airQualityPending = true;
      refreshPending = true;
    }
    return;
  }

  JsonObject place = doc["results"][0];
  if (!place["latitude"].is<float>() || !place["longitude"].is<float>()) {
    fail("ZIP code not found");
    return;
  }
  const float lat = place["latitude"];
  const float lon = place["longitude"];
  if (!isfinite(lat) || !isfinite(lon) || lat < -90 || lat > 90 || lon < -180 || lon > 180) {
    fail("Invalid weather location");
    return;
  }
  latitude = lat;
  longitude = lon;
  strlcpy(data.locationName, place["name"] | "", sizeof(data.locationName));
  needGeocode = false;
  data.errorMessage[0] = '\0';
  version++;
  hasAttempted = false; // fetch the forecast immediately after geocoding.
  refreshPending = true;
}

// one exit path for timeouts, bad data, and connection errors.
void FluxieWeatherRequest::fail(const char* message) {
  client.stop();
  state = State::IDLE;
  payload = "";
  if (airQuality) {
    airQuality = false;
    airQualityPending = false;
    data.airQualityValid = false;
    snprintf(data.airQualityError, sizeof(data.airQualityError), "AQI: %s", message);
    version++;
    return;
  }
  strlcpy(data.errorMessage, message, sizeof(data.errorMessage));
  version++;
}

// postal codes come from config too. escape them before building a request.
bool FluxieWeatherRequest::encodeQuery(const char* value, char* output, size_t size) {
  static constexpr char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const uint8_t* input = reinterpret_cast<const uint8_t*>(value); *input; input++) {
    const uint8_t c = *input;
    const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
    if (used + (plain ? 1 : 3) >= size) return false;
    if (plain) output[used++] = c;
    else {
      output[used++] = '%';
      output[used++] = hex[c >> 4];
      output[used++] = hex[c & 15];
    }
  }
  output[used] = '\0';
  return used > 0;
}
