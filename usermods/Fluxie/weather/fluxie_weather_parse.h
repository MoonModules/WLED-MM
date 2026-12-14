#pragma once

// only keep fields used on screen. API values stay metric until drawing.
bool FluxieWeatherRequest::parseForecast(JsonDocument& doc) {
  JsonObject current = doc["current"];
  if (!current["temperature_2m"].is<float>()) return false;

  FluxieWeatherData next;
  strlcpy(next.locationName, data.locationName, sizeof(next.locationName));
  next.temperature = current["temperature_2m"];
  if (!isfinite(next.temperature)) return false;
  next.feelsLike = current["apparent_temperature"] | next.temperature;
  next.windSpeed = current["wind_speed_10m"] | 0.0f;
  next.windSpeedValid = (current["wind_speed_10m"].is<int>() || current["wind_speed_10m"].is<float>()) &&
                        isfinite(next.windSpeed) && next.windSpeed >= 0;
  next.humidity = constrain(current["relative_humidity_2m"] | 0, 0, 100);
  const int weatherCode = current["weather_code"] | -1;
  next.weatherCodeValid = weatherCode >= 0 && weatherCode <= 99;
  next.weatherCode = next.weatherCodeValid ? uint16_t(weatherCode) : 0;
  const int day = current["is_day"] | -1;
  next.dayValid = day == 0 || day == 1;
  next.isDay = day == 1;
  strlcpy(next.description, weatherDescription(next.weatherCode), sizeof(next.description));

  JsonObject hourly = doc["hourly"];
  JsonArray temperatures = hourly["temperature_2m"];
  JsonArray precipitation = hourly["precipitation"];
  JsonArray times = hourly["time"];
  for (size_t i = 0; i < temperatures.size() && i < 24; i++) {
    const char* time = times[i];
    if (!time || strnlen(time, 32) < 13 || !temperatures[i].is<float>()) break;
    const int hour = (time[11] - '0') * 10 + time[12] - '0';
    const float temperature = temperatures[i];
    if (hour < 0 || hour > 23 || !isfinite(temperature)) break;
    next.hourly[i].hour = hour;
    next.hourly[i].temp = temperature;
    if (precipitation[i].is<float>()) {
      const float amount = precipitation[i];
      if (isfinite(amount) && amount >= 0) {
        next.hourly[i].precipAmount = amount;
        next.hourly[i].precipValid = true;
      }
    }
    next.hourlyCount++;
  }

  JsonObject daily = doc["daily"];
  JsonArray dates = daily["time"];
  for (size_t i = 0; i < dates.size() && i < 7; i++) {
    const char* date = dates[i];
    if (!date || strnlen(date, 16) != 10) break;
    int y, m, d;
    if (sscanf(date, "%4d-%2d-%2d", &y, &m, &d) != 3 || y < 1970 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31) break;
    if (!daily["temperature_2m_max"][i].is<float>() || !daily["temperature_2m_min"][i].is<float>()) break;

    FluxieDailyForecast& day = next.daily[i];
    day.tempMax = daily["temperature_2m_max"][i];
    day.tempMin = daily["temperature_2m_min"][i];
    if (!isfinite(day.tempMax) || !isfinite(day.tempMin)) break;
    day.precipSum = daily["precipitation_sum"][i] | 0.0f;
    if (daily["weather_code"][i].is<uint16_t>()) {
      day.weatherCode = daily["weather_code"][i];
    }

    // count from Thursday, 1970-01-01. avoid TimeLib's shared weekday cache.
    tmElements_t dateParts = {};
    dateParts.Year = CalendarYrToTm(y);
    dateParts.Month = m;
    dateParts.Day = d;
    static const char* const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    strlcpy(day.dayName, days[(makeTime(dateParts) / SECS_PER_DAY + 4) % 7], sizeof(day.dayName));
    next.dailyCount++;
  }

  // commit a complete snapshot; a bad response leaves the old one alone.
  next.valid = true;
  next.updated = millis();
  data = next;
  version++;
  return true;
}

// Open-Meteo Air Quality API: https://open-meteo.com/en/docs/air-quality-api
bool FluxieWeatherRequest::parseAirQuality(JsonDocument& doc) {
  JsonObject current = doc["current"];
  if (!current["us_aqi"].is<int>() && !current["us_aqi"].is<float>()) return false;
  const float aqi = current["us_aqi"];
  if (!isfinite(aqi) || aqi < 0 || aqi > 500) return false;
  data.airQualityIndex = uint16_t(aqi + 0.5f);
  data.airQualityValid = true;
  data.airQualityError[0] = '\0';
  version++;
  return true;
}

// Open-Meteo's codes, grouped into short screen labels.
// source: https://open-meteo.com/en/docs#weathervariables
const char* FluxieWeatherRequest::weatherDescription(uint16_t code) {
  switch (code) {
    case 0: return "Clear";
    case 1: return "Mostly clear";
    case 2: return "Partly cloudy";
    case 3: return "Overcast";
    case 45: case 48: return "Fog";
    case 51: case 53: case 55: return "Drizzle";
    case 56: case 57: return "Freezing drizzle";
    case 61: case 63: case 65: return "Rain";
    case 66: case 67: return "Freezing rain";
    case 71: case 73: case 75: case 77: return "Snow";
    case 80: case 81: case 82: return "Rain showers";
    case 85: case 86: return "Snow showers";
    case 95: return "Thunderstorm";
    case 96: case 99: return "Storm with hail";
    default: return "Unknown weather";
  }
}
