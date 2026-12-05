#pragma once

#include <Arduino.h>

// Простой неблокирующий таймер на millis().
class Timer {
 public:
  explicit Timer(uint32_t intervalMs) : interval_(intervalMs), last_(millis()) {}

  void setInterval(uint32_t intervalMs) { interval_ = intervalMs; }
  void restart() { last_ = millis(); }

  bool due() {
    const uint32_t now = millis();
    if (now - last_ < interval_) {
      return false;
    }
    last_ = now;
    return true;
  }

 private:
  uint32_t interval_;
  uint32_t last_;
};
