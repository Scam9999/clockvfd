#include "services/TimeService.h"

#include <ESP8266WiFi.h>

namespace {
// 2023-11-14: всё, что меньше, считаем «время не синхронизировано».
constexpr time_t kMinValidTime = 1700000000;
}  // namespace

void TimeService::begin(const Settings& settings) {
  timezone_ = settings.timezone;
  configure();
}

bool TimeService::applyTimezone(const String& timezone) {
  if (timezone.isEmpty() || timezone == timezone_) {
    return false;
  }
  timezone_ = timezone;
  // Уже синхронизированное время не сбрасывается: configTime меняет только TZ
  // и перезапускает SNTP, системные часы остаются валидными.
  configure();
  Serial.printf("[time] tz=%s\n", timezone_.c_str());
  return true;
}

void TimeService::tick() {
  if (synced() || WiFi.status() != WL_CONNECTED) {
    return;
  }
  if (millis() - lastAttempt_ < 30000) {
    return;
  }
  configure();
}

bool TimeService::synced() const { return time(nullptr) >= kMinValidTime; }

bool TimeService::localTime(struct tm& out) const {
  if (!synced()) {
    return false;
  }
  const time_t now = time(nullptr);
  localtime_r(&now, &out);
  return true;
}

void TimeService::configure() {
  configTime(timezone_.c_str(), "pool.ntp.org", "time.nist.gov");
  lastAttempt_ = millis();
}
