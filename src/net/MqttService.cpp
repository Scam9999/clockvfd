#include "net/MqttService.h"

#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <Updater.h>

#include "config/Settings.h"
#include "net/WifiService.h"
#include "services/MessageService.h"
#include "services/TimeService.h"
#include "services/WeatherService.h"
#include "version.h"

namespace {
// 1024 байта: discovery-конфиги HA длинные (~450–700 Б), дефолтных 256 не хватает.
constexpr uint16_t kBufferSize = 1024;
constexpr uint32_t kStateIntervalMs = 60000;  // публикация состояния не реже раза в минуту
constexpr uint32_t kRetryMinMs = 5000;
constexpr uint32_t kRetryMaxMs = 60000;
constexpr uint8_t kConfigsPerTick = 3;  // publish() блокирующий — не держим loop()

struct SensorDef {
  const char* object;
  const char* name;
  const char* deviceClass;  // nullptr — не задаём
  const char* unit;         // nullptr — без единиц
  const char* valueTemplate;
  const char* icon;  // nullptr — не задаём
  bool diagnostic;
};

const SensorDef kSensors[] = {
    {"temperature", "Температура", "temperature", "°C", "{{ value_json.temp }}", nullptr, false},
    {"humidity", "Влажность", "humidity", "%", "{{ value_json.humidity }}", nullptr, false},
    {"pressure", "Давление", "pressure", "hPa", "{{ value_json.pressure }}", nullptr, false},
    {"wind_speed", "Ветер", "wind_speed", "m/s", "{{ value_json.wind_speed }}", nullptr, false},
    {"wind_direction", "Направление ветра", nullptr, "°", "{{ value_json.wind_deg }}",
     "mdi:compass-outline", false},
    {"cloud_cover", "Облачность", nullptr, "%", "{{ value_json.cloud }}", "mdi:weather-cloudy",
     false},
    {"weather_state", "Состояние погоды", nullptr, nullptr, "{{ value_json.weather }}",
     "mdi:weather-partly-cloudy", false},
    {"uptime", "Время работы", "duration", "s", "{{ value_json.uptime }}", "mdi:clock-outline",
     true},
    {"rssi", "Сигнал Wi-Fi", "signal_strength", "dBm", "{{ value_json.rssi }}", nullptr, true},
    {"heap", "Свободная память", nullptr, "B", "{{ value_json.heap }}", "mdi:memory", true},
    // Диагностика перезагрузок и обрывов MQTT: помогает отличить рестарт платы
    // (boot_count растёт) от мигания unavailable из-за потери связи.
    {"boot_count", "Загрузок", nullptr, nullptr, "{{ value_json.boot_count }}", "mdi:restart", true},
    {"reset_reason", "Причина сброса", nullptr, nullptr, "{{ value_json.reset_reason }}",
     "mdi:information-outline", true},
    {"disconnects", "Обрывы MQTT", nullptr, nullptr, "{{ value_json.disconnects }}",
     "mdi:lan-disconnect", true},
};

constexpr uint8_t kSensorCount = sizeof(kSensors) / sizeof(kSensors[0]);
// + text, button, number (TTL), switch (ночной режим)
constexpr uint8_t kDiscoveryCount = kSensorCount + 4;

MqttService* g_mqtt = nullptr;

void mqttThunk(char* topic, uint8_t* payload, unsigned int length) {
  if (g_mqtt != nullptr) {
    g_mqtt->onMessage(topic, payload, length);
  }
}

// Человекочитаемая причина состояния PubSubClient — для лога COM-порта.
const char* mqttStateText(int state) {
  switch (state) {
    case MQTT_CONNECTION_TIMEOUT:
      return "connection timeout";
    case MQTT_CONNECTION_LOST:
      return "connection lost";
    case MQTT_CONNECT_FAILED:
      return "connect failed";
    case MQTT_DISCONNECTED:
      return "disconnected";
    case MQTT_CONNECTED:
      return "connected";
    case MQTT_CONNECT_BAD_PROTOCOL:
      return "bad protocol";
    case MQTT_CONNECT_BAD_CLIENT_ID:
      return "bad client id";
    case MQTT_CONNECT_UNAVAILABLE:
      return "unavailable";
    case MQTT_CONNECT_BAD_CREDENTIALS:
      return "bad credentials";
    case MQTT_CONNECT_UNAUTHORIZED:
      return "unauthorized";
    default:
      return "unknown";
  }
}

// Общий блок device: HA склеивает все сущности в одно устройство.
void addDeviceBlock(JsonDocument& doc, const String& deviceId, const String& configUrl) {
  JsonObject device = doc["device"].to<JsonObject>();
  JsonArray ids = device["identifiers"].to<JsonArray>();
  ids.add(deviceId);
  device["name"] = "ClockVFD";
  device["manufacturer"] = "DIY (ESP8266)";
  device["model"] = "Nixdorf BA63 20x2";
  device["sw_version"] = APP_VERSION;
  device["configuration_url"] = configUrl;
}
}  // namespace

void MqttService::begin(Settings& settings, WifiService& wifi, WeatherService& weather,
                        TimeService& time, MessageService& messages) {
  g_mqtt = this;
  settings_ = &settings;
  wifi_ = &wifi;
  weather_ = &weather;
  time_ = &time;
  messages_ = &messages;

  uint8_t mac[6] = {0};
  WiFi.macAddress(mac);
  char suffix[8];
  snprintf(suffix, sizeof(suffix), "%02x%02x", mac[4], mac[5]);
  deviceId_ = String("clockvfd_") + suffix;

  client_.setBufferSize(kBufferSize);
  client_.setCallback(mqttThunk);
  // Keepalive 60 с вместо дефолтных 15: брокер не рвёт сессию, если loop()
  // задержался (обработка веб-запроса, блокирующий publish). Симптом «мигания»
  // unavailable в HA при этом уходит; обрывы считает disconnects_.
  client_.setKeepAlive(60);
  // Ожидание данных в PubSubClient — 4 с (значение в секундах, дефолт 15).
  // Само TCP-подключение ограничено таймаутом WiFiClient (5 с по умолчанию),
  // поэтому недоступный брокер не останавливает часы надолго.
  client_.setSocketTimeout(4);
  applySettings(settings);

  Serial.printf("[mqtt] %s, device=%s\n", enabled_ ? "enabled" : "disabled", deviceId_.c_str());
}

void MqttService::applySettings(const Settings& settings) {
  const bool changed = settings.mqttEnabled != enabled_ || settings.mqttHost != host_ ||
                       settings.mqttPort != port_ || settings.mqttUser != user_ ||
                       settings.mqttPassword != password_ ||
                       settings.mqttBaseTopic != baseTopic_;

  enabled_ = settings.mqttEnabled;
  host_ = settings.mqttHost;
  port_ = settings.mqttPort;
  user_ = settings.mqttUser;
  password_ = settings.mqttPassword;
  baseTopic_ = settings.mqttBaseTopic;
  statusTopic_ = baseTopic_ + "/status";
  stateTopic_ = baseTopic_ + "/state";
  ttlStateTopic_ = baseTopic_ + "/config/ttl/state";
  prioStateTopic_ = baseTopic_ + "/config/prio/state";

  if (!enabled_) {
    client_.disconnect();
    wasConnected_ = false;
    discoveryIndex_ = 0;
    discoveryDone_ = false;
    return;
  }

  client_.setServer(host_.c_str(), port_);
  if (changed) {
    client_.disconnect();
    wasConnected_ = false;  // смена настроек — не считаем это обрывом связи
    discoveryIndex_ = 0;
    discoveryDone_ = false;
    retryDelayMs_ = kRetryMinMs;
    nextAttemptAt_ = millis() + 1000;
    Serial.printf("[mqtt] broker %s:%u topic=%s\n", host_.c_str(), port_, baseTopic_.c_str());
  }
}

void MqttService::tick() {
  if (!enabled_ || wifi_ == nullptr || !wifi_->isSta() || WiFi.status() != WL_CONNECTED) {
    return;
  }
  // Во время OTA flash занят записью — сетевой обмен MQTT не начинаем.
  if (Update.isRunning()) {
    return;
  }

  if (!client_.connected()) {
    if (wasConnected_) {
      // Соединение было и пропало: фиксируем обрыв и его причину в логе.
      wasConnected_ = false;
      ++disconnects_;
      Serial.printf("[mqtt] connection lost (%d: %s), total %lu, uptime %lu s, heap %u\n",
                    client_.state(), mqttStateText(client_.state()),
                    static_cast<unsigned long>(disconnects_), millis() / 1000UL,
                    ESP.getFreeHeap());
    }
    if (static_cast<int32_t>(millis() - nextAttemptAt_) < 0) {
      return;
    }
    connect();
    return;
  }

  wasConnected_ = true;
  client_.loop();

  if (!discoveryDone_) {
    publishDiscovery();
    return;
  }

  const uint32_t stamp = weather_ != nullptr ? weather_->data().updatedAtMs : 0;
  if (stamp != lastWeatherStamp_ || millis() - lastStateAt_ >= kStateIntervalMs) {
    publishState();
  }
}

void MqttService::connect() {
  char clientId[40];
  snprintf(clientId, sizeof(clientId), "%s-%06x", baseTopic_.c_str(),
           static_cast<unsigned>(ESP.getChipId()) & 0xFFFFFFu);

  Serial.printf("[mqtt] connecting %s:%u as %s\n", host_.c_str(), port_, clientId);

  // LWT: если часы пропадут, HA покажет устройство недоступным.
  const bool ok = user_.isEmpty()
                      ? client_.connect(clientId, nullptr, nullptr, statusTopic_.c_str(), 0, true,
                                        "offline")
                      : client_.connect(clientId, user_.c_str(), password_.c_str(),
                                        statusTopic_.c_str(), 0, true, "offline");
  if (!ok) {
    nextAttemptAt_ = millis() + retryDelayMs_;
    retryDelayMs_ = retryDelayMs_ < kRetryMaxMs ? retryDelayMs_ * 2 : kRetryMaxMs;
    Serial.printf("[mqtt] connect failed (state %d), retry in %lu ms\n", client_.state(),
                  static_cast<unsigned long>(retryDelayMs_));
    return;
  }

  retryDelayMs_ = kRetryMinMs;
  lastStateAt_ = 0;
  discoveryIndex_ = 0;
  discoveryDone_ = false;
  wasConnected_ = true;
  ++connects_;

  client_.publish(statusTopic_.c_str(), "online", true);
  subscribeCommands();
  publishState();
  publishConfigState();
  Serial.printf("[mqtt] connected (connect #%lu)\n", static_cast<unsigned long>(connects_));
}

void MqttService::subscribeCommands() {
  client_.subscribe(baseTopic("display/set").c_str());
  client_.subscribe(baseTopic("display/json").c_str());
  client_.subscribe(baseTopic("clear").c_str());
  client_.subscribe(baseTopic("config/ttl").c_str());
  client_.subscribe(baseTopic("config/prio").c_str());
}

void MqttService::publishDiscovery() {
  for (uint8_t n = 0; n < kConfigsPerTick && discoveryIndex_ < kDiscoveryCount; ++n) {
    const uint8_t index = discoveryIndex_++;
    if (index < kSensorCount) {
      publishSensorConfig(index);
    } else if (index == kSensorCount) {
      publishTextConfig();
    } else if (index == kSensorCount + 1) {
      publishButtonConfig();
    } else if (index == kSensorCount + 2) {
      publishNumberConfig();
    } else {
      publishSwitchConfig();
    }
  }
  if (discoveryIndex_ >= kDiscoveryCount) {
    discoveryDone_ = true;
    Serial.println("[mqtt] discovery published");
  }
}

void MqttService::publishSensorConfig(uint8_t index) {
  const SensorDef& def = kSensors[index];

  JsonDocument doc;
  doc["name"] = def.name;
  doc["unique_id"] = deviceId_ + "_" + def.object;
  doc["state_topic"] = stateTopic_;
  doc["value_template"] = def.valueTemplate;
  if (def.deviceClass != nullptr) {
    doc["device_class"] = def.deviceClass;
  }
  if (def.unit != nullptr) {
    doc["unit_of_measurement"] = def.unit;
  }
  if (def.icon != nullptr) {
    doc["icon"] = def.icon;
  }
  if (def.diagnostic) {
    doc["entity_category"] = "diagnostic";
  }
  doc["availability_topic"] = statusTopic_;
  addDeviceBlock(doc, deviceId_, configurationUrl());

  String payload;
  serializeJson(doc, payload);
  publishConfig("sensor", def.object, payload);
}

void MqttService::publishTextConfig() {
  JsonDocument doc;
  doc["name"] = "Сообщение на экран";
  doc["unique_id"] = deviceId_ + "_display";
  doc["command_topic"] = baseTopic("display/set");
  doc["state_topic"] = baseTopic("display/state");
  doc["max"] = 60;
  doc["icon"] = "mdi:message-text";
  doc["availability_topic"] = statusTopic_;
  addDeviceBlock(doc, deviceId_, configurationUrl());

  String payload;
  serializeJson(doc, payload);
  publishConfig("text", "display", payload);
}

void MqttService::publishButtonConfig() {
  JsonDocument doc;
  doc["name"] = "Очистить экран";
  doc["unique_id"] = deviceId_ + "_clear";
  doc["command_topic"] = baseTopic("clear");
  doc["payload_press"] = "clear";
  doc["icon"] = "mdi:close-circle-outline";
  doc["availability_topic"] = statusTopic_;
  addDeviceBlock(doc, deviceId_, configurationUrl());

  String payload;
  serializeJson(doc, payload);
  publishConfig("button", "clear", payload);
}

void MqttService::publishNumberConfig() {
  JsonDocument doc;
  doc["name"] = "Время показа сообщения";
  doc["unique_id"] = deviceId_ + "_ttl";
  doc["command_topic"] = baseTopic("config/ttl");
  doc["state_topic"] = ttlStateTopic_;
  doc["min"] = 0;
  doc["max"] = 3600;
  doc["step"] = 10;
  doc["mode"] = "box";
  doc["unit_of_measurement"] = "s";
  doc["icon"] = "mdi:timer-outline";
  doc["entity_category"] = "config";
  doc["availability_topic"] = statusTopic_;
  addDeviceBlock(doc, deviceId_, configurationUrl());

  String payload;
  serializeJson(doc, payload);
  publishConfig("number", "ttl", payload);
}

void MqttService::publishSwitchConfig() {
  JsonDocument doc;
  doc["name"] = "Показывать сообщения ночью";
  doc["unique_id"] = deviceId_ + "_night";
  doc["command_topic"] = baseTopic("config/prio");
  doc["state_topic"] = prioStateTopic_;
  doc["payload_on"] = "1";
  doc["payload_off"] = "0";
  doc["icon"] = "mdi:weather-night";
  doc["entity_category"] = "config";
  doc["availability_topic"] = statusTopic_;
  addDeviceBlock(doc, deviceId_, configurationUrl());

  String payload;
  serializeJson(doc, payload);
  publishConfig("switch", "night", payload);
}

void MqttService::publishConfig(const char* component, const char* object, const String& payload) {
  const String topic =
      String("homeassistant/") + component + "/" + deviceId_ + "_" + object + "/config";
  const bool ok = client_.publish(topic.c_str(), payload.c_str(), true);
  Serial.printf("[mqtt] %s %s (%u B)\n", ok ? "pub" : "FAIL", topic.c_str(),
                static_cast<unsigned>(payload.length()));
}

void MqttService::publishState() {
  JsonDocument doc;
  const bool hasWeather = weather_ != nullptr && weather_->hasData();
  if (hasWeather) {
    const WeatherData& w = weather_->data();
    // Один знак после запятой: HA не любит длинные «1038.7999».
    doc["temp"] = serialized(String(w.temperatureC, 1));
    doc["humidity"] = w.humidityPct;
    doc["pressure"] = serialized(String(w.pressureHpa, 1));
    doc["wind_speed"] = serialized(String(w.windSpeedMs, 1));
    doc["wind_deg"] = w.windDirectionDeg;
    doc["cloud"] = w.cloudCoverPct;
  }
  doc["weather"] = weather_ != nullptr ? weather_->stateName() : "disabled";
  doc["uptime"] = millis() / 1000UL;
  doc["rssi"] = wifi_ != nullptr ? wifi_->rssi() : 0;
  doc["heap"] = ESP.getFreeHeap();
  // Диагностика: если boot_count растёт — плата перезагружается;
  // если растёт только disconnects — рвётся связь с брокером/Wi-Fi.
  doc["boot_count"] = settings_ != nullptr ? settings_->bootCount : 0;
  doc["reset_reason"] = ESP.getResetReason();
  doc["disconnects"] = disconnects_;
  if (wifi_ != nullptr) {
    doc["ip"] = wifi_->ip();
  }
  struct tm value;
  if (time_ != nullptr && time_->localTime(value)) {
    char buf[9];
    strftime(buf, sizeof(buf), "%H:%M:%S", &value);
    doc["time"] = buf;
  }

  String payload;
  serializeJson(doc, payload);
  client_.publish(stateTopic_.c_str(), payload.c_str());

  lastStateAt_ = millis();
  lastWeatherStamp_ = hasWeather ? weather_->data().updatedAtMs : 0;
  ++publishedCount_;
}

void MqttService::publishDisplayState() {
  if (!client_.connected()) {
    return;
  }
  const String value = messages_ != nullptr ? messages_->currentText() : String();
  client_.publish(baseTopic("display/state").c_str(), value.c_str());
}

void MqttService::publishConfigState() {
  if (!client_.connected()) {
    return;
  }
  client_.publish(ttlStateTopic_.c_str(), String(defaultTtlSec_).c_str(), true);
  client_.publish(prioStateTopic_.c_str(), String(defaultPrio_).c_str(), true);
}

void MqttService::onMessage(char* topic, uint8_t* payload, unsigned int length) {
  if (messages_ == nullptr) {
    return;
  }

  String text;
  text.reserve(length + 1);
  for (unsigned int i = 0; i < length; ++i) {
    text += static_cast<char>(payload[i]);
  }

  const String setTopic = baseTopic("display/set");
  const String jsonTopic = baseTopic("display/json");
  const String clearTopic = baseTopic("clear");
  const String ttlTopic = baseTopic("config/ttl");
  const String prioTopic = baseTopic("config/prio");

  if (setTopic == topic) {
    // Текст из GUI Home Assistant: две строки, если есть "|" или перевод строки.
    // TTL и показ ночью берём из сущностей number/switch этого же устройства.
    const bool twoLines = text.indexOf('|') >= 0 || text.indexOf('\n') >= 0;
    messages_->show(text, defaultTtlSec_, defaultPrio_, twoLines);
    publishDisplayState();
    return;
  }

  if (ttlTopic == topic) {
    long value = text.toInt();
    if (value < 0) {
      value = 0;
    }
    if (value > 3600) {
      value = 3600;
    }
    if (static_cast<uint32_t>(value) == defaultTtlSec_) {
      return;  // значение не изменилось — не плодим публикации
    }
    defaultTtlSec_ = static_cast<uint32_t>(value);
    publishConfigState();
    Serial.printf("[mqtt] message ttl = %lu s\n", static_cast<unsigned long>(defaultTtlSec_));
    return;
  }

  if (prioTopic == topic) {
    const uint8_t prio = text.toInt() > 0 ? 1 : 0;
    if (prio == defaultPrio_) {
      return;  // значение не изменилось — не плодим публикации
    }
    defaultPrio_ = prio;
    publishConfigState();
    Serial.printf("[mqtt] show at night = %u\n", defaultPrio_);
    return;
  }

  if (jsonTopic == topic) {
    JsonDocument doc;
    if (deserializeJson(doc, text)) {
      Serial.println("[mqtt] bad json in display/json");
      return;
    }
    const String body = doc["text"] | "";
    const uint32_t ttl = doc["ttl"] | 60;
    const uint8_t prio = doc["prio"] | 0;
    const String layout = doc["layout"] | "bottom";
    messages_->show(body, ttl, prio, layout == "full");
    publishDisplayState();
    return;
  }

  if (clearTopic == topic) {
    messages_->clear();
    publishDisplayState();
  }
}

const char* MqttService::stateName() {
  if (!enabled_) {
    return "disabled";
  }
  if (client_.connected()) {
    return "connected";
  }
  const int state = client_.state();
  if (state == MQTT_CONNECT_BAD_CREDENTIALS || state == MQTT_CONNECT_UNAUTHORIZED) {
    return "auth-error";
  }
  return state == MQTT_DISCONNECTED ? "offline" : "error";
}

String MqttService::baseTopic(const char* suffix) const { return baseTopic_ + "/" + suffix; }

String MqttService::configurationUrl() const {
  if (wifi_ != nullptr) {
    const String ip = wifi_->ip();
    if (!ip.isEmpty()) {
      return String("http://") + ip + "/";
    }
  }
  return String("http://clockvfd.local/");
}


