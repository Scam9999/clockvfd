#include "display/Display.h"

namespace {
const char* const kWeekdays[] = {"Вс.", "Пн.", "Вт.", "Ср.", "Чт.", "Пт.", "Сб."};
const char* const kMonths[] = {"Янв.", "Фев.", "Март", "Апр.", "Май",  "Июня",
                               "Июля", "Авг.", "Сент", "Окт.", "Ноя.", "Дек."};

size_t utf8CharLen(uint8_t c) {
  if ((c & 0x80) == 0) return 1;
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;
}
}  // namespace

bool Display::begin() {
  serial_.begin(VFD_BAUD);
  vfd_.begin(serial_);

  // VFD питается отдельно (12 В) и после включения стартует медленнее ESP8266.
  // Без паузы команда выбора CP866 может потеряться — тогда кириллица
  // отображается «кракозябрами». Поэтому несколько попыток за ~2 секунды,
  // затем очистка и финальный выбор кодовой страницы.
  for (uint8_t attempt = 0; attempt < 4; ++attempt) {
    vfd_.setCodePage(CP_866);
    delay(500);
  }
  vfd_.clear();
  vfd_.home();
  vfd_.setCodePage(CP_866);
  return true;
}

void Display::ensureCodePage() { vfd_.setCodePage(CP_866); }

void Display::splash() { message("ClockVFD", "Загрузка..."); }

void Display::message(const String& line1, const String& line2) {
  writeLine(0, line1);
  writeLine(1, line2);
}

void Display::clock(const struct tm& value, const String& bottom) {
  writeLine(0, clockLine(value));
  writeLine(1, bottom);
}

void Display::nightClock(const struct tm& value) {
  writeLine(0, String("      ") + timeOnly(value) + "      ");
  writeLine(1, "");
}

void Display::otaStart() { message("Обновление", "Не выключайте!"); }

void Display::otaProgress(unsigned int progress, unsigned int total) {
  const unsigned int percent = total ? (progress * 100U) / total : 0U;
  char buf[8];
  snprintf(buf, sizeof(buf), "%3u%%", percent);
  message("Прошивка", String("Прогресс: ") + buf);
}

void Display::otaEnd(bool success) {
  if (success) {
    message("Прошивка готова", "Перезагрузка...");
  } else {
    message("Ошибка OTA", "Повторите попытку");
  }
}

void Display::writeLine(uint8_t row, const String& text) {
  vfd_.setCursor(0, row);
  vfd_.print(fitLine(text));
}

String Display::fitLine(const String& text) {
  String out;
  out.reserve(VFD_COLUMNS);

  size_t index = 0;
  size_t chars = 0;
  while (index < text.length() && chars < static_cast<size_t>(VFD_COLUMNS)) {
    const size_t len = utf8CharLen(static_cast<uint8_t>(text[index]));
    if (index + len > text.length()) {
      break;
    }
    out += text.substring(index, index + len);
    index += len;
    ++chars;
  }
  while (chars < static_cast<size_t>(VFD_COLUMNS)) {
    out += ' ';
    ++chars;
  }
  return out;
}

String Display::clockLine(const struct tm& value) {
  char day[3];
  snprintf(day, sizeof(day), "%2d", value.tm_mday);
  return timeOnly(value) + "  " + kWeekdays[value.tm_wday % 7] + day + "-" +
         kMonths[value.tm_mon % 12];
}

String Display::timeOnly(const struct tm& value) {
  char buf[9];
  snprintf(buf, sizeof(buf), "%02d:%02d:%02d", value.tm_hour, value.tm_min, value.tm_sec);
  return String(buf);
}
