#pragma once

#include <Arduino.h>
#include <time.h>

#include "config/Settings.h"

class TimeService {
 public:
  void begin(const Settings& settings);
  void tick();

  // Применяет новый часовой пояс без перезагрузки: TZ переустанавливается,
  // SNTP продолжает работать (configTime повторно вызывает tzset + sntp_init).
  // Возвращает true, если пояс действительно изменился.
  bool applyTimezone(const String& timezone);

  bool synced() const;
  bool localTime(struct tm& out) const;

 private:
  String timezone_;
  uint32_t lastAttempt_ = 0;

  void configure();
};
