#pragma once

// location edits invalidate in-flight results. no socket work happens here.
void FluxieWeather::setZipCode(const char* zip) {
  if (!zip || !zip[0] || strncmp(zipCode, zip, sizeof(zipCode)) == 0) return;
  strlcpy(zipCode, zip, sizeof(zipCode));
  generation++;
  data = FluxieWeatherData();
  refreshPending = true;
}

void FluxieWeather::setCoordinates(float lat, float lon) {
  if (!isfinite(lat) || !isfinite(lon) || lat < -90 || lat > 90 || lon < -180 || lon > 180) return;
  if (!zipCode[0] && lat == latitude && lon == longitude) return;
  zipCode[0] = '\0';
  latitude = lat;
  longitude = lon;
  generation++;
  data = FluxieWeatherData();
  refreshPending = true;
}

// exchange snapshots without waiting. queues keep only the latest request and result.
void FluxieWeather::loop(bool enabled) {
#ifdef ARDUINO_ARCH_ESP32
  if (!startAttempted) {
    startAttempted = true;
    startWorker();
  }
  if (!task) return;
  if (enabled != wasEnabled || (enabled && refreshPending)) {
    Request next = {};
    strlcpy(next.zip, zipCode, sizeof(next.zip));
    next.latitude = latitude;
    next.longitude = longitude;
    next.generation = generation;
    next.enabled = enabled;
    xQueueOverwrite(requests, &next);
    refreshPending = false;
    wasEnabled = enabled;
  }
  Result next;
  if (xQueueReceive(results, &next, 0) == pdTRUE && next.generation == generation) {
    data = next.data;
    latitude = next.latitude;
    longitude = next.longitude;
  }
#else
  // platforms without FreeRTOS keep the original cooperative reader.
  if (!enabled) {
    if (wasEnabled) request.cancel();
    wasEnabled = false;
    return;
  }
  if (refreshPending || !wasEnabled) {
    if (zipCode[0]) request.setZipCode(zipCode);
    else request.setCoordinates(latitude, longitude);
    request.refresh();
    refreshPending = false;
  }
  wasEnabled = true;
  request.loop();
  data = request.get();
  latitude = request.getLatitude();
  longitude = request.getLongitude();
#endif
}

#ifdef ARDUINO_ARCH_ESP32
// start once, after setup. allocation failure leaves local controls working.
void FluxieWeather::startWorker() {
  requests = xQueueCreate(1, sizeof(Request));
  results = xQueueCreate(1, sizeof(Result));
  if (requests && results && xTaskCreate(runWorker, "Fluxie weather", 8192, this, 1, &task) == pdPASS) return;
  if (requests) vQueueDelete(requests);
  if (results) vQueueDelete(results);
  requests = nullptr;
  results = nullptr;
  task = nullptr;
  strlcpy(data.errorMessage, "Weather worker unavailable", sizeof(data.errorMessage));
}

// only this task owns the connection. a slow DNS lookup cannot hold up drawing.
void FluxieWeather::runWorker(void* arg) {
  auto* weather = static_cast<FluxieWeather*>(arg);
  bool active = false;
  uint32_t generation = 0;
  uint32_t publishedVersion = weather->request.version;
  for (;;) {
    Request next;
    if (xQueueReceive(weather->requests, &next, 0) == pdTRUE) {
      if (!next.enabled || next.generation != generation) weather->request.cancel();
      generation = next.generation;
      active = next.enabled;
      if (active) {
        if (next.zip[0]) weather->request.setZipCode(next.zip);
        else weather->request.setCoordinates(next.latitude, next.longitude);
        weather->request.refresh();
      }
    }
    if (active) weather->request.loop();
    if (weather->request.version != publishedVersion) {
      Result result;
      result.data = weather->request.get();
      result.latitude = weather->request.getLatitude();
      result.longitude = weather->request.getLongitude();
      result.generation = generation;
      xQueueOverwrite(weather->results, &result);
      publishedVersion = weather->request.version;
    }
    // let the UI, input sampler, and idle watchdog run between reads.
    delay(10);
  }
}
#endif
