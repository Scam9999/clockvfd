#include "net/WebService.h"

#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <time.h>

#include "config/Settings.h"
#include "display/Display.h"
#include "net/MqttService.h"
#include "net/WifiService.h"
#include "services/MessageService.h"
#include "services/TimeService.h"
#include "services/WeatherService.h"
#include "ui/Page.h"
#include "version.h"

namespace {
struct Zone {
  const char* value;
  const char* label;
};

const Zone kZones[] = {
    {"EET-2", "Калининград (UTC+2)"},   {"MSK-3", "Москва (UTC+3)"},
    {"SAMT-4", "Самара (UTC+4)"},        {"YEKT-5", "Екатеринбург/Пермь (UTC+5)"},
    {"OMST-6", "Омск (UTC+6)"},         {"KRAT-7", "Красноярск (UTC+7)"},
    {"IRKT-8", "Иркутск (UTC+8)"},       {"YAKT-9", "Якутск (UTC+9)"},
    {"VLAT-10", "Владивосток (UTC+10)"}, {"MAGT-11", "Магадан (UTC+11)"},
    {"PETT-12", "Камчатка (UTC+12)"},    {"UTC0", "UTC (UTC+0)"},
};

String uptimeText(uint32_t seconds) {
  if (seconds < 60UL) {
    return String(seconds) + " с";
  }
  const uint32_t minutes = seconds / 60UL;
  if (minutes < 60UL) {
    return String(minutes) + " мин";
  }
  char buf[32];
  snprintf(buf, sizeof(buf), "%lu ч %lu мин", static_cast<unsigned long>(minutes / 60UL),
           static_cast<unsigned long>(minutes % 60UL));
  return String(buf);
}

String clockText(const struct tm& value) {
  char buf[9];
  strftime(buf, sizeof(buf), "%H:%M:%S", &value);
  return String(buf);
}

String dateText(const struct tm& value) {
  static const char* const kDays[] = {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"};
  char buf[24];
  snprintf(buf, sizeof(buf), "%s %02d.%02d", kDays[value.tm_wday % 7], value.tm_mday,
           value.tm_mon + 1);
  return String(buf);
}

String shortAge(uint32_t seconds) {
  if (seconds < 60UL) {
    return String(seconds) + " с";
  }
  return String(seconds / 60UL) + " мин";
}
}  // namespace

void WebService::begin(Settings& settings, WifiService& wifi, TimeService& time,
                       WeatherService& weather, Display& display, MqttService& mqtt,
                       MessageService& messages) {
  settings_ = &settings;
  wifi_ = &wifi;
  time_ = &time;
  weather_ = &weather;
  display_ = &display;
  mqtt_ = &mqtt;
  messages_ = &messages;

  server_.on("/", HTTP_GET, [this]() { handleRoot(); });
  server_.on("/save", HTTP_POST, [this]() { handleSave(); });
  server_.on("/reset", HTTP_POST, [this]() { handleReset(); });
  server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
  server_.on("/api/dash", HTTP_GET, [this]() { handleDash(); });
  server_.on("/api/scan", HTTP_GET, [this]() { handleScan(); });
  server_.on("/api/message", HTTP_POST, [this]() { handleMessage(); });
  server_.on("/api/message/clear", HTTP_POST, [this]() { handleMessageClear(); });
  server_.onNotFound([this]() { handleNotFound(); });

  updater_.setup(&server_, "/update");
  server_.begin();
  Serial.println("[web] http://<ip>/ , OTA /update");
}

void WebService::tick() {
  server_.handleClient();

  if (rebootAt_ != 0 && static_cast<int32_t>(millis() - rebootAt_) >= 0) {
    Serial.println("[web] rebooting...");
    Serial.flush();
    delay(50);
    ESP.restart();
  }
}

void WebService::handleRoot() {
  server_.send(200, "text/html; charset=utf-8", renderPage());
}

String WebService::renderPage(const String& error) const {
  String page;
  page.reserve(11700);
  page += FPSTR(PAGE_HEAD);

  if (!error.isEmpty()) {
    page += "<p class='err'>";
    page += htmlEscape(error);
    page += "</p>";
  }

  // Мини-дашборд рисуется на клиенте из /api/dash: страница остаётся небольшой
  // (на слабом Wi-Fi большой HTML не доезжает), а данные обновляются каждые 5 с.
  page += "<div class='card'><div class='dash' id='dash'></div></div>";

  page += "<form method='post' action='/save'>";

  page += "<div class='card'><fieldset><legend>Wi-Fi</legend>";
  page += "<label for='ssid'>Сеть</label>";
  page += "<div class='cb'><input id='ssid' name='ssid' value='";
  page += htmlEscape(settings_->wifiSsid);
  page += "' maxlength='32' required autocomplete='off'>";
  page += "<button type='button' id='ssidPick' class='ib' title='Список сетей'>&#9662;</button>";
  page += "<button type='button' id='ssidScan' class='ib' title='Обновить список сетей'>&#8635;</button>";
  page += "</div><ul id='nets' class='dl' hidden></ul>";
  page += "<label for='password'>Пароль</label>";
  page += "<input id='password' name='password' type='password' maxlength='63' placeholder='";
  page += settings_->hasWifiPassword() ? "задан, оставьте пустым" : "пароль Wi-Fi";
  page += "' autocomplete='new-password'>";
  page += "<p class='hint'>Пусто — оставить текущий. При смене сети пустой пароль = открытая сеть. "
          "Новая сеть или пароль применяются после перезагрузки.</p>";
  page += "</fieldset></div>";

  page += "<div class='card'><fieldset><legend>Время</legend>";
  page += "<label for='tz'>Часовой пояс</label><select id='tz' name='tz'>";
  for (const auto& zone : kZones) {
    page += "<option value='";
    page += zone.value;
    page += "'";
    if (settings_->timezone == zone.value) {
      page += " selected";
    }
    page += ">";
    page += zone.label;
    page += "</option>";
  }
  if (!validTimezone(settings_->timezone)) {
    page += "<option value='";
    page += htmlEscape(settings_->timezone);
    page += "' selected>Другой (";
    page += htmlEscape(settings_->timezone);
    page += ")</option>";
  }
  page += "</select>";

  page += "<label for='nightStart'>Ночной режим: с</label>";
  page += "<input id='nightStart' name='nightStart' type='number' min='0' max='23' value='";
  page += String(settings_->nightStartHour);
  page += "' required>";
  page += "<label for='nightEnd'>Ночной режим: до</label>";
  page += "<input id='nightEnd' name='nightEnd' type='number' min='0' max='23' value='";
  page += String(settings_->nightEndHour);
  page += "' required>";
  page += "<p class='hint'>В ночное время на экране только часы. Если начало и конец совпадают — режим выключен.</p>";
  page += "</fieldset></div>";

  page += "<div class='card'><fieldset><legend>Погода</legend>";
  page += "<label class='check'><input id='weatherEnabled' name='weatherEnabled' type='checkbox' value='1'";
  if (settings_->weatherEnabled) {
    page += " checked";
  }
  page += "> Показывать погоду на экране</label>";
  page += "<label for='latitude'>Широта</label>";
  page += "<input id='latitude' name='latitude' type='number' step='0.000001' min='-90' max='90' value='";
  page += String(settings_->latitude, 6);
  page += "' required>";
  page += "<label for='longitude'>Долгота</label>";
  page += "<input id='longitude' name='longitude' type='number' step='0.000001' min='-180' max='180' value='";
  page += String(settings_->longitude, 6);
  page += "' required>";
  page += "<p class='hint'>Источник: Open-Meteo (без ключа). Обновление раз в 10 минут.</p>";
  page += "</fieldset></div>";

  page += "<div class='card'><fieldset><legend>Устройство</legend>";
  page += "<label for='hostname'>Имя в сети (mDNS)</label>";
  page += "<input id='hostname' name='hostname' value='";
  page += htmlEscape(settings_->hostname);
  page += "' maxlength='32' pattern='[A-Za-z0-9-]+' required>";
  page += "<p class='hint'>Адрес: http://";
  page += htmlEscape(settings_->hostname);
  page += ".local (новое имя применяется после перезагрузки)</p>";
  page += "</fieldset></div>";

  page += "<div class='card'><fieldset><legend>Home Assistant</legend>";
  page += "<label class='check'><input id='mqttEnabled' name='mqttEnabled' type='checkbox' value='1'";
  if (settings_->mqttEnabled) {
    page += " checked";
  }
  page += "> Отдавать данные в MQTT (Home Assistant)</label>";
  page += "<label for='mqttHost'>Брокер (IP или имя)</label>";
  page += "<input id='mqttHost' name='mqttHost' value='";
  page += htmlEscape(settings_->mqttHost);
  page += "' maxlength='64' placeholder='192.168.100.10' autocomplete='off'>";
  page += "<label for='mqttPort'>Порт</label>";
  page += "<input id='mqttPort' name='mqttPort' type='number' min='1' max='65535' value='";
  page += String(settings_->mqttPort);
  page += "' required>";
  page += "<label for='mqttUser'>Пользователь</label>";
  page += "<input id='mqttUser' name='mqttUser' value='";
  page += htmlEscape(settings_->mqttUser);
  page += "' maxlength='32' autocomplete='off'>";
  page += "<label for='mqttPassword'>Пароль</label>";
  page += "<input id='mqttPassword' name='mqttPassword' type='password' maxlength='64' placeholder='";
  page += settings_->mqttPassword.isEmpty() ? "пароль MQTT" : "задан, оставьте пустым";
  page += "' autocomplete='new-password'>";
  page += "<label for='mqttTopic'>Базовый топик</label>";
  page += "<input id='mqttTopic' name='mqttTopic' value='";
  page += htmlEscape(settings_->mqttBaseTopic);
  page += "' maxlength='32' pattern='[A-Za-z0-9_-]+' required>";
  page += "<p class='hint'>Устройство само появится в Home Assistant (MQTT Discovery). "
          "Применяется сразу, без перезагрузки. Пароль хранится в /config.json в открытом виде.</p>";
  page += FPSTR(PAGE_HELP_HA);
  page += "</fieldset></div>";

  page += "<button type='submit'>Сохранить</button>";
  page += "<p class='hint'>Часовой пояс, ночной режим, координаты и погода применяются сразу. "
          "Wi-Fi и имя устройства — после перезагрузки.</p>";
  page += "</form>";

  page += "<form method='post' action='/reset'>";
  page += "<button class='secondary' type='submit'>Сбросить настройки</button></form>";

  page += "<p class='foot'><a href='/update'>Обновление прошивки (OTA)</a><span>Версия ";
  page += APP_VERSION;
  page += "</span></p>";
  page += FPSTR(PAGE_TAIL);
  return page;
}

String WebService::renderRebootPage(const String& message) const {
  String page;
  page.reserve(1800);
  page += FPSTR(PAGE_HEAD);
  page += "<div class='card'><p>";
  page += htmlEscape(message);
  page += "</p><p class='hint'>Устройство перезагружается. Подключитесь к сети и откройте http://";
  page += htmlEscape(settings_->hostname);
  page += ".local</p></div>";
  page += FPSTR(PAGE_TAIL);
  return page;
}

String WebService::renderAppliedPage(const String& message) const {
  String page;
  page.reserve(1800);
  page += FPSTR(PAGE_HEAD);
  page += "<div class='card'><p>";
  page += htmlEscape(message);
  page += "</p><p class='hint'>Перезагрузка не требуется — изменения уже действуют. "
          "Wi-Fi и имя устройства по-прежнему применяются только после перезагрузки.</p></div>";
  page += "<div class='card'><p><a href='/'>← Вернуться к настройкам</a></p></div>";
  page += FPSTR(PAGE_TAIL);
  return page;
}

void WebService::handleSave() {
  String ssid = server_.arg("ssid");
  String password = server_.arg("password");
  String timezone = server_.arg("tz");
  String hostname = server_.arg("hostname");
  ssid.trim();
  timezone.trim();
  hostname.trim();

  const int nightStart = server_.arg("nightStart").toInt();
  const int nightEnd = server_.arg("nightEnd").toInt();
  const float latitude = server_.arg("latitude").toFloat();
  const float longitude = server_.arg("longitude").toFloat();
  const bool weatherEnabled = server_.hasArg("weatherEnabled");

  String mqttHost = server_.arg("mqttHost");
  String mqttUser = server_.arg("mqttUser");
  String mqttPassword = server_.arg("mqttPassword");
  String mqttTopic = server_.arg("mqttTopic");
  mqttHost.trim();
  mqttUser.trim();
  mqttTopic.trim();
  const long mqttPort = server_.arg("mqttPort").toInt();
  const bool mqttEnabled = server_.hasArg("mqttEnabled");

  if (ssid.isEmpty() || ssid.length() > 32) {
    sendError("Укажите SSID сети (1–32 байта).");
    return;
  }
  if (password.length() > 63) {
    sendError("Пароль Wi-Fi длиннее 63 символов.");
    return;
  }
  if (!validTimezone(timezone)) {
    sendError("Неизвестный часовой пояс.");
    return;
  }
  if (!validHostname(hostname)) {
    sendError("Имя: латинские буквы, цифры и дефис, 1–32 символа.");
    return;
  }
  if (nightStart < 0 || nightStart > 23 || nightEnd < 0 || nightEnd > 23) {
    sendError("Часы ночного режима должны быть в диапазоне 0–23.");
    return;
  }
  if (latitude < -90.0f || latitude > 90.0f || longitude < -180.0f || longitude > 180.0f) {
    sendError("Координаты: широта −90…90, долгота −180…180.");
    return;
  }
  if (mqttEnabled && mqttHost.isEmpty()) {
    sendError("Укажите адрес MQTT-брокера или снимите галочку Home Assistant.");
    return;
  }
  if (mqttPort < 1 || mqttPort > 65535) {
    sendError("Порт MQTT должен быть в диапазоне 1–65535.");
    return;
  }
  if (mqttTopic.isEmpty() || mqttTopic.length() > 32) {
    sendError("Базовый топик: 1–32 символа.");
    return;
  }
  for (size_t i = 0; i < mqttTopic.length(); ++i) {
    const char c = mqttTopic[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok) {
      sendError("Базовый топик: только латиница, цифры, «_» и «-».");
      return;
    }
  }

  const bool ssidChanged = ssid != settings_->wifiSsid;
  const bool passwordChanged =
      !ssidChanged && !password.isEmpty() && password != settings_->wifiPassword;
  if (ssidChanged) {
    settings_->wifiPassword = password;  // пустой пароль = открытая сеть
  } else if (!password.isEmpty()) {
    settings_->wifiPassword = password;
  }

  hostname.toLowerCase();
  const bool hostnameChanged = hostname != settings_->hostname;
  settings_->wifiSsid = ssid;
  settings_->timezone = timezone;
  settings_->hostname = hostname;
  settings_->nightStartHour = static_cast<uint8_t>(nightStart);
  settings_->nightEndHour = static_cast<uint8_t>(nightEnd);
  settings_->weatherEnabled = weatherEnabled;
  settings_->latitude = latitude;
  settings_->longitude = longitude;
  settings_->mqttEnabled = mqttEnabled && !mqttHost.isEmpty();
  settings_->mqttHost = mqttHost;
  settings_->mqttPort = static_cast<uint16_t>(mqttPort);
  settings_->mqttUser = mqttUser;
  if (!mqttPassword.isEmpty()) {
    settings_->mqttPassword = mqttPassword;  // пусто — оставить текущий
  }
  settings_->mqttBaseTopic = mqttTopic;

  if (!settings_->save()) {
    sendError("Не удалось сохранить настройки во flash.");
    return;
  }

  // Часовой пояс и погода применяются на лету: модули получают новые значения сразу.
  // Ночной режим main.cpp читает из Settings при каждой отрисовке — тоже без рестарта.
  time_->applyTimezone(settings_->timezone);
  weather_->applySettings(*settings_);
  mqtt_->applySettings(*settings_);

  // Wi-Fi и mDNS-имя фиксируются при старте (WiFi.begin, MDNS.begin, ArduinoOTA),
  // поэтому их смена по-прежнему требует перезагрузки.
  if (ssidChanged || passwordChanged || hostnameChanged) {
    Serial.printf("[web] settings saved, reboot required: ssid=%d password=%d host=%d\n",
                  static_cast<int>(ssidChanged), static_cast<int>(passwordChanged),
                  static_cast<int>(hostnameChanged));
    display_->message("Настройки сохранены", "Перезагрузка...");
    server_.send(200, "text/html; charset=utf-8",
                 renderRebootPage("Настройки сохранены. Wi-Fi и имя устройства применяются "
                                  "после перезагрузки."));
    rebootAt_ = millis() + 1500;
    return;
  }

  // Дисплей не трогаем: часы перерисуются в ближайшую секунду и покажут результат сами.
  Serial.println("[web] settings applied without reboot");
  server_.send(200, "text/html; charset=utf-8", renderAppliedPage("Настройки применены."));
}

void WebService::sendError(const String& message) {
  server_.send(400, "text/html; charset=utf-8", renderPage(message));
}

void WebService::handleReset() {
  settings_->reset();
  Serial.println("[web] settings reset");
  display_->message("Сброс настроек", "Перезагрузка...");
  server_.send(200, "text/html; charset=utf-8", renderRebootPage("Настройки сброшены."));
  rebootAt_ = millis() + 1500;
}

void WebService::handleStatus() {
  JsonDocument doc;
  doc["version"] = APP_VERSION;
  doc["mode"] = wifi_->modeName();
  doc["ip"] = wifi_->ip();
  doc["ssid"] = wifi_->ssid();
  doc["rssi"] = wifi_->rssi();
  doc["uptime"] = millis() / 1000UL;
  doc["heap"] = ESP.getFreeHeap();
  doc["timeSynced"] = time_->synced();
  // Диагностика перезагрузок: "Power on", "Software Watchdog", "Exception" и т.п.
  doc["resetReason"] = ESP.getResetReason();
  doc["resetInfo"] = ESP.getResetInfo();
  doc["weatherEnabled"] = weather_->enabled();
  doc["weatherValid"] = weather_->hasData();
  doc["weatherState"] = weather_->stateName();
  doc["weatherFetchMs"] = weather_->lastFetchMs();
  doc["mqttEnabled"] = mqtt_->enabled();
  doc["mqttState"] = mqtt_->stateName();
  doc["mqttDevice"] = mqtt_->deviceId();
  doc["mqttPublished"] = mqtt_->publishedCount();
  doc["mqttTtl"] = mqtt_->messageTtl();
  doc["mqttNight"] = mqtt_->messageAtNight();
  doc["messageActive"] = messages_->active();
  if (messages_->active()) {
    doc["messageText"] = messages_->currentText();
    doc["messageTtl"] = messages_->remainingSeconds();
    doc["messagePriority"] = messages_->priority();
  }
  if (weather_->hasData()) {
    const WeatherData& w = weather_->data();
    doc["weatherAge"] = weather_->ageSeconds();
    doc["weatherTempC"] = w.temperatureC;
    doc["weatherWindMs"] = w.windSpeedMs;
    doc["weatherWindDeg"] = w.windDirectionDeg;
    doc["weatherHumidity"] = w.humidityPct;
    doc["weatherPressureHpa"] = w.pressureHpa;
    doc["weatherCloudPct"] = w.cloudCoverPct;
  } else {
    doc["weatherError"] = weather_->lastError();
  }

  struct tm value;
  if (time_->localTime(value)) {
    doc["time"] = clockText(value);
  }

  String body;
  serializeJson(doc, body);
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json; charset=utf-8", body);
}

void WebService::handleDash() {
  JsonDocument doc;
  JsonArray items = doc.to<JsonArray>();
  auto add = [&items](const char* key, const String& value, const String& sub) {
    JsonObject item = items.add<JsonObject>();
    item["k"] = key;
    item["v"] = value;
    if (!sub.isEmpty()) {
      item["s"] = sub;
    }
  };

  struct tm value;
  if (time_->localTime(value)) {
    add("Время", clockText(value), dateText(value));
  } else {
    add("Время", "--:--:--", "нет синхронизации");
  }

  if (weather_->enabled() && weather_->hasData()) {
    const WeatherData& w = weather_->data();
    add("Температура", String(w.temperatureC, 1) + " °C", weather_->stateName());
    add("Ветер", String(w.windSpeedMs, 1) + " м/с", String(w.windDirectionDeg) + "°");
    add("Влажность", String(w.humidityPct) + " %", "");
    add("Давление", String(static_cast<int>(w.pressureHpa * 0.750062f + 0.5f)) + " мм",
        String(w.pressureHpa, 1) + " гПа");
    add("Облачность", String(w.cloudCoverPct) + " %", "");
    add("Обновлено", shortAge(weather_->ageSeconds()), String(weather_->lastFetchMs()) + " мс");
  } else {
    add("Погода", weather_->enabled() ? "нет данных" : "выключена",
        weather_->enabled() ? weather_->stateName() : String("в настройках"));
  }

  if (wifi_->isSta()) {
    add("Wi-Fi", String(wifi_->rssi()) + " dBm", wifi_->ssid());
  } else {
    add("Wi-Fi", "точка доступа", wifi_->apSsid());
  }

  add("Память", String(ESP.getFreeHeap() / 1024.0f, 1) + " КБ",
      String("фрагм. ") + String(ESP.getHeapFragmentation()) + " %");
  add("Работает", uptimeText(millis() / 1000UL), String("прошивка ") + APP_VERSION);

  if (mqtt_->enabled()) {
    add("Home Assistant", mqtt_->stateName(), mqtt_->host() + ":" + String(mqtt_->port()));
  } else {
    add("Home Assistant", "выключен", "MQTT не настроен");
  }

  if (messages_->active()) {
    String text = messages_->currentText();
    if (text.length() > 40) {
      text = text.substring(0, 40) + "...";
    }
    add("Сообщение", String(messages_->remainingSeconds()) + " с", text);
  } else {
    add("Сообщение", "нет", "");
  }

  add("Устройство", settings_->hostname + ".local", wifi_->ip());
  add("Топик MQTT", settings_->mqttBaseTopic,
      String(mqtt_->publishedCount()) + " публикаций");
  add("Перезагрузка", ESP.getResetReason(),
      wifi_->isSta() ? String("режим STA") : String("точка доступа"));

  String body;
  serializeJson(doc, body);
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json; charset=utf-8", body);
}

void WebService::handleScan() {
  const int count = WiFi.scanNetworks();
  JsonDocument doc;
  JsonArray items = doc.to<JsonArray>();
  for (int i = 0; i < count; ++i) {
    JsonObject item = items.add<JsonObject>();
    item["ssid"] = WiFi.SSID(i);
    item["rssi"] = WiFi.RSSI(i);
    item["secure"] = WiFi.encryptionType(i) != ENC_TYPE_NONE;
  }
  WiFi.scanDelete();

  String body;
  serializeJson(doc, body);
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json; charset=utf-8", body);
}

void WebService::handleMessage() {
  String text = server_.arg("text");
  if (text.length() > 120) {
    text.remove(120);  // защита от гигантских строк в RAM
  }
  const String mode = server_.arg("mode");
  const String layout = server_.arg("layout");

  long ttlArg = server_.hasArg("ttl") ? server_.arg("ttl").toInt() : 60;
  if (ttlArg < 0) {
    ttlArg = 0;
  }
  if (ttlArg > 3600) {
    ttlArg = 3600;
  }

  const uint8_t priority = server_.arg("prio").toInt() > 0 ? 1 : 0;
  // По умолчанию занимаем обе строки; layout=bottom или mode=screen оставляют часы сверху.
  const bool fullScreen = !(layout == "bottom" || mode == "screen");

  messages_->show(text, static_cast<uint32_t>(ttlArg), priority, fullScreen);

  JsonDocument doc;
  doc["ok"] = !messages_->currentText().isEmpty();
  doc["text"] = messages_->currentText();
  doc["fullScreen"] = messages_->fullScreen();
  doc["ttl"] = messages_->remainingSeconds();

  String body;
  serializeJson(doc, body);
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json; charset=utf-8", body);
}

void WebService::handleMessageClear() {
  messages_->clear();
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void WebService::handleNotFound() {
  if (!wifi_->isSta()) {
    server_.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
    server_.send(302, "text/plain", "");
    return;
  }
  server_.send(404, "text/plain; charset=utf-8", "Not found");
}

String WebService::htmlEscape(const String& input) {
  String out;
  out.reserve(input.length() + 8);
  for (size_t i = 0; i < input.length(); ++i) {
    const char c = input[i];
    switch (c) {
      case 0x26: out += "&amp;"; break;
      case 0x3C: out += "&lt;"; break;
      case 0x3E: out += "&gt;"; break;
      case 0x22: out += "&quot;"; break;
      case 0x27: out += "&#39;"; break;
      default: out += c; break;
    }
  }
  return out;
}

bool WebService::validHostname(const String& name) {
  if (name.isEmpty() || name.length() > 32) {
    return false;
  }
  if (name[0] == '-' || name[name.length() - 1] == '-') {
    return false;
  }
  for (size_t i = 0; i < name.length(); ++i) {
    const char c = name[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '-';
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool WebService::validTimezone(const String& value) {
  for (const auto& zone : kZones) {
    if (value == zone.value) {
      return true;
    }
  }
  return false;
}


