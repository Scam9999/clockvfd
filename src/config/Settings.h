#pragma once

#include <Arduino.h>

// Пользовательские настройки. Хранятся в /config.json на LittleFS.
struct Settings {
  uint16_t version = 1;

  // Растёт на каждом старте. В HA видно, была ли перезагрузка (boot_count
  // увеличился) или только обрыв MQTT (boot_count не меняется).
  uint32_t bootCount = 0;

  String wifiSsid;
  String wifiPassword;

  String timezone = "YEKT-5";
  String hostname = "ClockVFD";
  uint8_t nightStartHour = 22;
  uint8_t nightEndHour = 8;

  float latitude = 58.839277f;
  float longitude = 57.554554f;
  bool weatherEnabled = true;
  String weatherProvider = "open-meteo";
  String weatherApiKey;

  // MQTT / Home Assistant (MQTT Discovery). Пустой mqttHost — обмен выключен.
  bool mqttEnabled = false;
  String mqttHost;
  uint16_t mqttPort = 1883;
  String mqttUser;
  String mqttPassword;
  String mqttBaseTopic = "clockvfd";

  // true — файл прочитан и разобран; false — используются значения по умолчанию.
  bool load();
  bool save() const;
  void reset();

  bool hasWifi() const { return !wifiSsid.isEmpty(); }
  bool hasWifiPassword() const { return !wifiPassword.isEmpty(); }
  bool isNightHour(uint8_t hour) const;

 private:
  void sanitize();
};
