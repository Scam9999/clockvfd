#include <Arduino.h>
#include <ESP8266mDNS.h>

#include "config/Settings.h"
#include "display/Display.h"
#include "net/MqttService.h"
#include "net/OtaService.h"
#include "net/WebService.h"
#include "net/WifiService.h"
#include "services/MessageService.h"
#include "services/TimeService.h"
#include "services/WeatherService.h"
#include "util/Timer.h"
#include "version.h"

Settings settings;
Display display;
WifiService wifi;
TimeService timeService;
WeatherService weather;
MessageService messages;
WebService webService;
OtaService otaService;
MqttService mqtt;

Timer clockTimer(1000);
Timer apTimer(2000);
Timer weatherScreenTimer(5000);
uint8_t weatherScreen = 0;

namespace {
void renderClock() {
  struct tm value;
  if (!timeService.localTime(value)) {
    display.message("Синхронизация", wifi.ip());
    return;
  }
  const bool night = settings.isNightHour(static_cast<uint8_t>(value.tm_hour));

  // Сообщение из Home Assistant (MQTT): с приоритетом 1 показываем даже ночью.
  if (messages.active() && (!night || messages.priority() > 0)) {
    String line1;
    String line2;
    messages.lines(line1, line2);
    if (messages.fullScreen()) {
      display.message(line1, line2);
    } else {
      display.clock(value, line1);
    }
    return;
  }

  if (night) {
    display.nightClock(value);
    return;
  }

  String bottom;
  if (weather.enabled() && weather.hasData()) {
    static bool wasValid = false;
    if (!wasValid) {
      wasValid = true;
      weatherScreenTimer.restart();
    }
    if (weatherScreenTimer.due()) {
      weatherScreen = static_cast<uint8_t>((weatherScreen + 1) % 5);
    }
    bottom = weather.screenText(weatherScreen);
  } else {
    bottom = String("IP ") + wifi.ip();
  }
  display.clock(value, bottom);
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.printf("ClockVFD %s\n", APP_VERSION);

  if (!settings.load()) {
    Serial.println("[main] no saved settings, defaults applied");
  }
  // Счётчик загрузок: публикуется в HA (sensor boot_count). Если он растёт —
  // плата перезагружалась; если растёт только disconnects — рвалась связь MQTT.
  ++settings.bootCount;
  settings.save();
  Serial.printf("[main] boot #%lu, reset reason: %s\n",
                static_cast<unsigned long>(settings.bootCount), ESP.getResetReason().c_str());

  display.begin();
  display.splash();

  wifi.begin(settings, display);
  timeService.begin(settings);
  weather.begin(settings);
  mqtt.begin(settings, wifi, weather, timeService, messages);
  webService.begin(settings, wifi, timeService, weather, display, mqtt, messages);
  otaService.begin(settings, display);
  MDNS.addService("http", "tcp", 80);

  // Повторно подтверждаем CP866 после всех блокирующих инициализаций:
  // если VFD включался вместе с платой, первый выбор кодовой страницы мог потеряться.
  display.ensureCodePage();

  clockTimer.restart();
  apTimer.restart();

  Serial.printf("[main] mode=%s ip=%s host=%s.local\n", wifi.modeName(), wifi.ip().c_str(),
                settings.hostname.c_str());
}

void loop() {
  webService.tick();
  otaService.tick();
  wifi.tick();
  timeService.tick();
  weather.tick();
  mqtt.tick();

  if (wifi.isSta()) {
    if (clockTimer.due()) {
      renderClock();
    }
  } else if (apTimer.due()) {
    display.message(String("AP: ") + wifi.apSsid(), wifi.ip());
  }
}
