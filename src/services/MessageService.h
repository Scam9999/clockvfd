#pragma once

#include <Arduino.h>

// Сообщение на экран, пришедшее извне (MQTT/HTTP). Живёт только в RAM:
// внешняя система (Home Assistant) присылает его повторно, флеш не изнашиваем.
// Дисплей трогает только main.cpp — модуль отдаёт готовые строки.
class MessageService {
 public:
  // text: "\n" или "|" делит сообщение на две строки.
  // ttlSec == 0 — показывать до отмены. priority 1 — показывать и в ночном режиме.
  // fullScreen — занять обе строки, иначе только нижнюю (часы сверху остаются).
  void show(const String& text, uint32_t ttlSec, uint8_t priority, bool fullScreen);
  void clear();

  // false, если сообщения нет или срок истёк (состояние при этом очищается).
  bool active();
  bool fullScreen() const { return fullScreen_; }
  uint8_t priority() const { return priority_; }
  // 0 — бессрочно либо сообщения нет.
  uint32_t remainingSeconds() const;
  // Текст в исходном виде (для /api/status и state-топика).
  String currentText();

  // Строки для экрана с учётом бегущей строки (окно по VFD_COLUMNS символов).
  void lines(String& line1, String& line2);

 private:
  String raw1_;
  String raw2_;
  bool fullScreen_ = false;
  uint8_t priority_ = 0;
  uint32_t expiresAt_ = 0;  // 0 — бессрочно
  uint32_t offset_ = 0;     // сдвиг бегущей строки в символах
  uint32_t lastShiftMs_ = 0;

  void advance();
  static void window(const String& text, uint32_t offset, String& out);
  static size_t charCount(const String& text);
  static size_t byteAt(const String& text, size_t charIndex);
};
