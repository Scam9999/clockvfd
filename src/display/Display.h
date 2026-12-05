#pragma once

#include <Arduino.h>
#include <NixdorfVFD.h>
#include <SoftwareSerial.h>
#include <time.h>

#include "hardware/BoardConfig.h"

// Фасад над NixdorfVFD: только 20×2, UTF-8 → CP866 внутри библиотеки.
class Display {
 public:
  bool begin();

  void splash();
  void ensureCodePage();
  void message(const String& line1, const String& line2 = "");
  void clock(const struct tm& value, const String& bottom);
  void nightClock(const struct tm& value);

  void otaStart();
  void otaProgress(unsigned int progress, unsigned int total);
  void otaEnd(bool success);

 private:
  SoftwareSerial serial_{-1, VFD_TX_PIN, VFD_INVERTED};  // RX не используется
  NixdorfVFD vfd_;

  void writeLine(uint8_t row, const String& text);
  static String fitLine(const String& text);
  static String clockLine(const struct tm& value);
  static String timeOnly(const struct tm& value);
};
