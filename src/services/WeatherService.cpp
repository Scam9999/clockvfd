#include "services/WeatherService.h"

#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <math.h>

namespace {
constexpr uint32_t kRefreshMs = 10UL * 60UL * 1000UL;
constexpr uint32_t kRetryMinMs = 60UL * 1000UL;
constexpr uint32_t kRetryMaxMs = 10UL * 60UL * 1000UL;
constexpr int kRxTimeoutSec = 8;             // таймаут приёма в asyncHTTPrequest, секунды
constexpr uint32_t kHardDeadlineMs = 12000;  // страховка, если соединение «зависло»
constexpr int kHttpOk = 200;
// После смены настроек не начинаем запрос в том же такте, что и ответ на /save:
// сначала должен уйти HTTP-ответ, иначе на слабом Wi-Fi возможен обрыв страницы.
constexpr uint32_t kApplyDelayMs = 1500;
// asyncHTTPrequest::readyStateUnsent / readyStateDone: enum объявлен внутри класса,
// снаружи недоступен.
constexpr int kReadyStateUnsent = 0;
constexpr int kReadyStateDone = 4;
}  // namespace

void WeatherService::begin(const Settings& settings) {
  applySettings(settings);
  nextAttemptAt_ = millis() + 3000;  // даём Wi-Fi и SNTP подняться

  // Колбэк выполняется в контексте lwIP: только фиксируем факт ответа.
  // Разбор JSON и обновление состояния — в tick(), в контексте loop().
  request_.onReadyStateChange([this](void*, asyncHTTPrequest* req, int readyState) {
    if (readyState != kReadyStateDone) {
      return;
    }
    responseCode_ = req->responseHTTPcode();
    responseReady_ = true;
  });

  Serial.printf("[weather] %s, lat=%.6f lon=%.6f\n", enabled_ ? "enabled" : "disabled", latitude_,
                longitude_);
}

void WeatherService::applySettings(const Settings& settings) {
  const bool wasEnabled = enabled_;
  const bool locationChanged = fabsf(settings.latitude - latitude_) > 0.0000005f ||
                               fabsf(settings.longitude - longitude_) > 0.0000005f;

  enabled_ = settings.weatherEnabled;
  latitude_ = settings.latitude;
  longitude_ = settings.longitude;

  if (!enabled_) {
    // Ответ, если он ещё в пути, просто проигнорируем: abort() небезопасен (см. tick()).
    state_ = State::Idle;
    responseReady_ = false;
    data_.valid = false;
    lastError_ = "disabled";
    if (wasEnabled) {
      Serial.println("[weather] disabled by settings");
    }
    return;
  }

  if (!wasEnabled) {
    Serial.println("[weather] enabled by settings");
  }
  if (locationChanged) {
    // Прежние данные относятся к другой точке — сразу убираем их с экрана.
    data_.valid = false;
    state_ = State::Idle;
    responseReady_ = false;
    lastError_ = "";
    Serial.printf("[weather] location changed: lat=%.6f lon=%.6f\n", latitude_, longitude_);
  }

  // Сбрасываем backoff только если настройки погоды реально изменились:
  // иначе «Сохранить» без правок каждый раз дёргало бы Open-Meteo вне расписания.
  if (!wasEnabled || locationChanged) {
    retryDelayMs_ = kRetryMinMs;
    nextAttemptAt_ = millis() + kApplyDelayMs;
  }
}

void WeatherService::tick() {
  if (!enabled_ || WiFi.status() != WL_CONNECTED) {
    if (state_ == State::Waiting) {
      // abort() намеренно не вызываем: в ESPAsyncTCP он приводит к use-after-free
      // (tcp_abort → _error → _discard_cb → _onDisconnect → delete _client внутри abort()).
      // Сокет закроется сам по ошибке lwIP или по таймауту библиотеки.
      state_ = State::Idle;
      responseReady_ = false;
      lastError_ = "WiFi lost";
    }
    return;
  }

  if (state_ == State::Waiting) {
    if (!responseReady_) {
      if (millis() - fetchStartedMs_ >= kHardDeadlineMs) {
        // Перестаём ждать локально; соединение закроет библиотека по своему таймауту.
        state_ = State::Idle;
        responseReady_ = false;
        finishFailure("timeout");
      }
      return;
    }
    consumeResponse();
    return;
  }

  if (static_cast<int32_t>(millis() - nextAttemptAt_) < 0) {
    return;
  }
  // Во время OTA Update занят записью flash — сетевой обмен не начинаем.
  if (Update.isRunning()) {
    return;
  }
  startFetch();
}

uint32_t WeatherService::ageSeconds() const {
  if (!data_.valid) {
    return 0;
  }
  return (millis() - data_.updatedAtMs) / 1000UL;
}

void WeatherService::startFetch() {
  // Предыдущий запрос ещё не завершён (например, висит DNS) — подождём:
  // open() в этом состоянии вернёт false, а abort() в ESPAsyncTCP небезопасен.
  const int ready = request_.readyState();
  if (ready != kReadyStateUnsent && ready != kReadyStateDone) {
    nextAttemptAt_ = millis() + 2000;
    return;
  }

  char url[320];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.6f&longitude=%.6f"
           "&current=temperature_2m,relative_humidity_2m,pressure_msl,cloud_cover,"
           "wind_speed_10m,wind_direction_10m&wind_speed_unit=ms&timezone=UTC",
           latitude_, longitude_);

  responseReady_ = false;
  responseCode_ = 0;
  fetchStartedMs_ = millis();

  if (!request_.open("GET", url)) {
    finishFailure(String("HTTP open failed (state ") + request_.readyState() + ")");
    return;
  }
  request_.setTimeout(kRxTimeoutSec);
  if (!request_.send()) {
    finishFailure("HTTP send failed");
    return;
  }
  state_ = State::Waiting;
}

void WeatherService::consumeResponse() {
  const int code = responseCode_ != 0 ? responseCode_ : request_.responseHTTPcode();
  state_ = State::Idle;
  responseReady_ = false;
  lastFetchMs_ = millis() - fetchStartedMs_;

  if (code != kHttpOk) {
    finishFailure(String("HTTP ") + code);
    return;
  }

  // responseText() отдаёт накопленный xbuf (chunked уже разобран библиотекой).
  // Вызываем только отсюда — в контексте loop(), не в колбэке lwIP.
  const String payload = request_.responseText();
  if (payload.isEmpty()) {
    finishFailure("empty response");
    return;
  }

  JsonDocument doc;
  const DeserializationError error = deserializeJson(doc, payload);
  if (error) {
    finishFailure(String("JSON ") + error.c_str());
    return;
  }

  JsonObject current = doc["current"].as<JsonObject>();
  // is<float>() в ArduinoJson истинно для любого числа (целого тоже) и ложно для null,
  // поэтому одна проверка закрывает и «ключа нет», и «не число».
  if (current.isNull() || !current["temperature_2m"].is<float>() ||
      !current["relative_humidity_2m"].is<float>() || !current["pressure_msl"].is<float>() ||
      !current["cloud_cover"].is<float>() || !current["wind_speed_10m"].is<float>() ||
      !current["wind_direction_10m"].is<float>()) {
    finishFailure("no current fields");
    return;
  }

  data_.temperatureC = current["temperature_2m"].as<float>();
  data_.humidityPct = current["relative_humidity_2m"].as<int>();
  data_.pressureHpa = current["pressure_msl"].as<float>();
  data_.cloudCoverPct = current["cloud_cover"].as<int>();
  data_.windSpeedMs = current["wind_speed_10m"].as<float>();
  data_.windDirectionDeg = current["wind_direction_10m"].as<int>();
  data_.updatedAtMs = millis();
  data_.valid = true;
  lastError_ = "";
  retryDelayMs_ = kRetryMinMs;
  nextAttemptAt_ = millis() + kRefreshMs;

  Serial.printf("[weather] t=%.1f wind=%.1f/%d hum=%d press=%.1f cloud=%d (%u ms)\n",
                data_.temperatureC, data_.windSpeedMs, data_.windDirectionDeg, data_.humidityPct,
                data_.pressureHpa, data_.cloudCoverPct, static_cast<unsigned>(lastFetchMs_));
}

void WeatherService::finishFailure(const String& reason) {
  lastFetchMs_ = millis() - fetchStartedMs_;
  lastError_ = reason;
  nextAttemptAt_ = millis() + retryDelayMs_;
  retryDelayMs_ = (retryDelayMs_ < kRetryMaxMs) ? retryDelayMs_ * 2 : kRetryMaxMs;
  Serial.printf("[weather] %s\n", reason.c_str());
}

const char* WeatherService::stateName() const {
  if (!enabled_) {
    return "disabled";
  }
  if (state_ == State::Waiting) {
    return "fetching";
  }
  if (data_.valid) {
    return "ok";
  }
  return lastError_.isEmpty() ? "idle" : "error";
}

String WeatherService::screenText(uint8_t index) const {
  if (!data_.valid) {
    return "Погода: нет данных";
  }

  char buf[64];
  switch (index % 5) {
    case 0:
      snprintf(buf, sizeof(buf), "Температура: %d C", static_cast<int>(lroundf(data_.temperatureC)));
      break;
    case 1:
      snprintf(buf, sizeof(buf), "Ветер: %dм/с %s", static_cast<int>(lroundf(data_.windSpeedMs)),
               windDirectionText(data_.windDirectionDeg));
      break;
    case 2:
      snprintf(buf, sizeof(buf), "Влажность: %d%%", data_.humidityPct);
      break;
    case 3:
      snprintf(buf, sizeof(buf), "Давл.: %d мм.рт.ст",
               static_cast<int>(lroundf(data_.pressureHpa * 0.750062f)));
      break;
    default:
      snprintf(buf, sizeof(buf), "На небе: %s", cloudText(data_.cloudCoverPct));
      break;
  }
  return String(buf);
}

const char* WeatherService::windDirectionText(int degrees) {
  if (degrees < 0) {
    degrees += 360;
  }
  degrees %= 360;
  if (degrees < 23 || degrees >= 338) return "С";
  if (degrees < 68) return "СВ";
  if (degrees < 113) return "В";
  if (degrees < 158) return "ЮВ";
  if (degrees < 203) return "Ю";
  if (degrees < 248) return "ЮЗ";
  if (degrees < 293) return "З";
  return "СЗ";
}

const char* WeatherService::cloudText(int cover) {
  if (cover <= 10) return "Ясно";
  if (cover <= 30) return "Малооблачно";
  if (cover <= 60) return "Перем. обл.";
  if (cover <= 80) return "Облачно";
  return "Пасмурно";
}
