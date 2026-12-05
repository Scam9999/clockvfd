#pragma once

// ============================================================
// АППАРАТНАЯ КОНФИГУРАЦИЯ — меняйте под своё железо
// ============================================================
// По умолчанию: ESP8266MOD, VFD Nixdorf BA63 20×2,
// TX → GPIO4 (D2), 9600 бод, инвертированная логика.
//
// Можно переопределить в platformio.ini через build_flags:
//   -D VFD_TX_PIN=4
//   -D VFD_BAUD=9600
//   -D VFD_INVERTED=true

#ifndef VFD_TX_PIN
#define VFD_TX_PIN 4  // ESP8266 GPIO (D2). Не номер пина Arduino!
#endif

#ifndef VFD_BAUD
#define VFD_BAUD 9600
#endif

#ifndef VFD_INVERTED
#define VFD_INVERTED true  // RS-232 логика дисплея инвертирована
#endif

// Nixdorf BA63: 20 колонок × 2 строки. Библиотека рассчитана на 20.
#ifndef VFD_COLUMNS
#define VFD_COLUMNS 20
#endif
