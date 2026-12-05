#pragma once

#include <Arduino.h>
#include <asyncHTTPrequest.h>

#include "config/Settings.h"

struct WeatherData {
  bool valid = false;
  float temperatureC = 0;
  float windSpeedMs = 0;
  int windDirectionDeg = 0;
  int humidityPct = 0;
  float pressureHpa = 0;
  int cloudCoverPct = 0;
  uint32_t updatedAtMs = 0;
};

class WeatherService {
 public:
  void begin(const Settings& settings);
  // Применяет настройки погоды без перезагрузки (включение и координаты).
  // После смены координат данные сбрасываются и запрос идёт сразу.
  void applySettings(const Settings& settings);
  void tick();

  bool enabled() const { return enabled_; }
  bool hasData() const { return data_.valid; }
  const WeatherData& data() const { return data_; }
  uint32_t ageSeconds() const;
  const String& lastError() const { return lastError_; }

  // Диагностика для /api/status: фаза запроса и длительность последнего.
  const char* stateName() const;
  uint32_t lastFetchMs() const { return lastFetchMs_; }

  // 0 — температура, 1 — ветер, 2 — влажность, 3 — давление, 4 — облачность.
  String screenText(uint8_t index) const;

 private:
  enum class State : uint8_t { Idle, Waiting };

  bool enabled_ = false;
  float latitude_ = 0;
  float longitude_ = 0;
  WeatherData data_;
  uint32_t nextAttemptAt_ = 0;
  uint32_t retryDelayMs_ = 60000;
  String lastError_;

  // Запрос выполняется в фоне (lwIP), поэтому loop() не блокируется.
  asyncHTTPrequest request_;
  State state_ = State::Idle;
  volatile bool responseReady_ = false;  // выставляется из колбэка в контексте lwIP
  int responseCode_ = 0;
  uint32_t fetchStartedMs_ = 0;
  uint32_t lastFetchMs_ = 0;

  void startFetch();
  void consumeResponse();
  void finishFailure(const String& reason);
  static const char* windDirectionText(int degrees);
  static const char* cloudText(int cover);
};
