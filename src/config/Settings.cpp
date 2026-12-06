#include "config/Settings.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

namespace {
constexpr char kPath[] = "/config.json";
constexpr char kBackupPath[] = "/config.bak";
constexpr char kTmpPath[] = "/config.tmp";

constexpr uint16_t kVersion = 1;
constexpr uint8_t kDefaultNightStart = 22;
constexpr uint8_t kDefaultNightEnd = 8;
constexpr float kDefaultLat = 58.839277f;
constexpr float kDefaultLon = 57.554554f;

bool mountFs() {
  if (LittleFS.begin()) {
    return true;
  }
  Serial.println("[settings] LittleFS mount failed, formatting...");
  LittleFS.format();
  return LittleFS.begin();
}
}  // namespace

bool Settings::load() {
  if (!mountFs()) {
    Serial.println("[settings] LittleFS unavailable, using defaults");
    reset();
    return false;
  }

  File file = LittleFS.open(kPath, "r");
  if (!file) {
    file = LittleFS.open(kBackupPath, "r");
  }
  if (!file) {
    reset();
    return false;
  }

  JsonDocument doc;
  const DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error) {
    Serial.printf("[settings] JSON error: %s\n", error.c_str());
    reset();
    return false;
  }

  version = doc["version"] | kVersion;
  bootCount = doc["boot"]["count"] | 0UL;
  wifiSsid = doc["wifi"]["ssid"] | "";
  wifiPassword = doc["wifi"]["password"] | "";
  timezone = doc["time"]["tz"] | "YEKT-5";
  hostname = doc["ui"]["hostname"] | "ClockVFD";
  nightStartHour = doc["night"]["start"] | kDefaultNightStart;
  nightEndHour = doc["night"]["end"] | kDefaultNightEnd;
  latitude = doc["weather"]["lat"] | kDefaultLat;
  longitude = doc["weather"]["lon"] | kDefaultLon;
  weatherEnabled = doc["weather"]["enabled"] | true;
  weatherProvider = doc["weather"]["provider"] | "open-meteo";
  weatherApiKey = doc["weather"]["apiKey"] | "";
  mqttEnabled = doc["mqtt"]["enabled"] | false;
  mqttHost = doc["mqtt"]["host"] | "";
  mqttPort = doc["mqtt"]["port"] | 1883;
  mqttUser = doc["mqtt"]["user"] | "";
  mqttPassword = doc["mqtt"]["password"] | "";
  mqttBaseTopic = doc["mqtt"]["topic"] | "clockvfd";
  sanitize();
  return true;
}

bool Settings::save() const {
  if (!mountFs()) {
    Serial.println("[settings] LittleFS unavailable, save failed");
    return false;
  }

  JsonDocument doc;
  doc["version"] = version;
  doc["boot"]["count"] = bootCount;

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["ssid"] = wifiSsid;
  wifi["password"] = wifiPassword;

  doc["time"]["tz"] = timezone;
  doc["night"]["start"] = nightStartHour;
  doc["night"]["end"] = nightEndHour;

  JsonObject weather = doc["weather"].to<JsonObject>();
  weather["provider"] = weatherProvider;
  weather["lat"] = latitude;
  weather["lon"] = longitude;
  weather["enabled"] = weatherEnabled;
  weather["apiKey"] = weatherApiKey;

  doc["ui"]["hostname"] = hostname;

  JsonObject mqtt = doc["mqtt"].to<JsonObject>();
  mqtt["enabled"] = mqttEnabled;
  mqtt["host"] = mqttHost;
  mqtt["port"] = mqttPort;
  mqtt["user"] = mqttUser;
  mqtt["password"] = mqttPassword;
  mqtt["topic"] = mqttBaseTopic;

  File tmp = LittleFS.open(kTmpPath, "w");
  if (!tmp) {
    Serial.println("[settings] cannot open temp file");
    return false;
  }
  const size_t written = serializeJson(doc, tmp);
  tmp.close();
  if (written == 0) {
    LittleFS.remove(kTmpPath);
    return false;
  }

  LittleFS.remove(kBackupPath);
  if (LittleFS.exists(kPath)) {
    LittleFS.rename(kPath, kBackupPath);
  }
  LittleFS.remove(kPath);
  if (!LittleFS.rename(kTmpPath, kPath)) {
    Serial.println("[settings] rename failed");
    if (LittleFS.exists(kBackupPath)) {
      LittleFS.rename(kBackupPath, kPath);
    }
    return false;
  }
  return true;
}

void Settings::reset() {
  *this = Settings();
  LittleFS.remove(kPath);
  LittleFS.remove(kBackupPath);
  LittleFS.remove(kTmpPath);
}

bool Settings::isNightHour(uint8_t hour) const {
  if (nightStartHour == nightEndHour) {
    return false;
  }
  if (nightStartHour < nightEndHour) {
    return hour >= nightStartHour && hour < nightEndHour;
  }
  return hour >= nightStartHour || hour < nightEndHour;
}

void Settings::sanitize() {
  if (version == 0) {
    version = kVersion;
  }

  wifiSsid.trim();
  if (wifiSsid.length() > 32) {
    wifiSsid.remove(32);
  }
  if (wifiPassword.length() > 63) {
    wifiPassword.remove(63);
  }

  timezone.trim();
  if (timezone.isEmpty() || timezone.length() > 40) {
    timezone = "YEKT-5";
  }

  hostname.trim();
  if (hostname.isEmpty() || hostname.length() > 32) {
    hostname = "ClockVFD";
  }

  if (nightStartHour > 23) {
    nightStartHour = 23;
  }
  if (nightEndHour > 23) {
    nightEndHour = 23;
  }

  if (latitude < -90.0f || latitude > 90.0f) {
    latitude = kDefaultLat;
  }
  if (longitude < -180.0f || longitude > 180.0f) {
    longitude = kDefaultLon;
  }

  if (weatherProvider != "open-meteo" && weatherProvider != "owm") {
    weatherProvider = "open-meteo";
  }

  mqttHost.trim();
  if (mqttHost.length() > 64) {
    mqttHost.remove(64);
  }
  mqttUser.trim();
  if (mqttUser.length() > 32) {
    mqttUser.remove(32);
  }
  if (mqttPassword.length() > 64) {
    mqttPassword.remove(64);
  }

  mqttBaseTopic.trim();
  bool topicOk = !mqttBaseTopic.isEmpty() && mqttBaseTopic.length() <= 32;
  for (size_t i = 0; topicOk && i < mqttBaseTopic.length(); ++i) {
    const char c = mqttBaseTopic[i];
    const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                         (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!allowed) {
      topicOk = false;
    }
  }
  if (!topicOk) {
    mqttBaseTopic = "clockvfd";
  }

  if (mqttPort == 0) {
    mqttPort = 1883;
  }
  if (mqttHost.isEmpty()) {
    mqttEnabled = false;  // без адреса брокера обмен невозможен
  }
}
