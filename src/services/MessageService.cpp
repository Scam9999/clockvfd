#include "services/MessageService.h"

#include "hardware/BoardConfig.h"

namespace {
// Шаг бегущей строки. renderClock() вызывается раз в секунду, поэтому
// фактически это один символ в секунду — как раз читаемо на 20 колонках.
constexpr uint32_t kShiftMs = 600;
// Пауза перед повторным проходом строки (в символах).
constexpr size_t kScrollPause = 5;

size_t utf8Len(uint8_t c) {
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;
}
}  // namespace

void MessageService::show(const String& text, uint32_t ttlSec, uint8_t priority, bool fullScreen) {
  String body = text;
  body.trim();
  if (body.isEmpty()) {
    clear();
    return;
  }

  int split = body.indexOf('\n');
  const int pipe = body.indexOf('|');
  if (split < 0 || (pipe >= 0 && pipe < split)) {
    split = pipe;
  }

  String first = split >= 0 ? body.substring(0, split) : body;
  String second = split >= 0 ? body.substring(split + 1) : String();
  first.trim();
  second.trim();

  fullScreen_ = fullScreen;
  priority_ = priority;
  if (fullScreen_) {
    raw1_ = first;
    raw2_ = second;
  } else {
    raw1_ = second.isEmpty() ? first : first + " " + second;
    raw2_ = "";
  }

  offset_ = 0;
  lastShiftMs_ = millis();
  expiresAt_ = ttlSec == 0 ? 0 : millis() + ttlSec * 1000UL;

  Serial.printf("[msg] show prio=%u ttl=%lu full=%d: %s\n", priority,
                static_cast<unsigned long>(ttlSec), static_cast<int>(fullScreen_), raw1_.c_str());
}

void MessageService::clear() {
  if (!raw1_.isEmpty() || !raw2_.isEmpty()) {
    Serial.println("[msg] cleared");
  }
  raw1_ = "";
  raw2_ = "";
  fullScreen_ = false;
  priority_ = 0;
  expiresAt_ = 0;
  offset_ = 0;
}

bool MessageService::active() {
  if (raw1_.isEmpty() && raw2_.isEmpty()) {
    return false;
  }
  if (expiresAt_ != 0 && static_cast<int32_t>(millis() - expiresAt_) >= 0) {
    clear();
    return false;
  }
  return true;
}

uint32_t MessageService::remainingSeconds() const {
  if (expiresAt_ == 0) {
    return 0;
  }
  const int32_t left = static_cast<int32_t>(expiresAt_ - millis());
  return left > 0 ? static_cast<uint32_t>(left / 1000) : 0;
}

String MessageService::currentText() {
  if (!active()) {
    return "";
  }
  return raw2_.isEmpty() ? raw1_ : raw1_ + "|" + raw2_;
}

void MessageService::lines(String& line1, String& line2) {
  advance();
  window(raw1_, offset_, line1);
  if (fullScreen_) {
    window(raw2_, offset_, line2);
  } else {
    line2 = "";
  }
}

void MessageService::advance() {
  if (millis() - lastShiftMs_ < kShiftMs) {
    return;
  }
  lastShiftMs_ = millis();
  ++offset_;
}

void MessageService::window(const String& text, uint32_t offset, String& out) {
  const size_t total = charCount(text);
  if (total <= static_cast<size_t>(VFD_COLUMNS)) {
    out = text;
    return;
  }
  const size_t maxStart = total - static_cast<size_t>(VFD_COLUMNS);
  const size_t cycle = maxStart + kScrollPause;
  size_t start = offset % cycle;
  if (start > maxStart) {
    start = maxStart;  // пауза на последнем окне
  }
  out = text.substring(byteAt(text, start), byteAt(text, start + VFD_COLUMNS));
}

size_t MessageService::charCount(const String& text) {
  size_t count = 0;
  for (size_t i = 0; i < text.length(); i += utf8Len(static_cast<uint8_t>(text[i]))) {
    ++count;
  }
  return count;
}

size_t MessageService::byteAt(const String& text, size_t charIndex) {
  size_t i = 0;
  size_t count = 0;
  while (i < text.length() && count < charIndex) {
    i += utf8Len(static_cast<uint8_t>(text[i]));
    ++count;
  }
  return i;
}
