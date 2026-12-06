#pragma once

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFiClient.h>

class Settings;
class WifiService;
class WeatherService;
class TimeService;
class MessageService;

// MQTT + Home Assistant MQTT Discovery.
// При подключении публикуются retained-конфиги в homeassistant/<компонент>/<id>/config,
// поэтому устройство появляется в HA само, без правки configuration.yaml.
// Вся сеть — в tick() (контекст loop()); сообщения складываются в MessageService,
// дисплей по-прежнему обновляет только main.cpp.
class MqttService {
 public:
  void begin(Settings& settings, WifiService& wifi, WeatherService& weather, TimeService& time,
             MessageService& messages);
  void tick();
  // Применяет настройки без перезагрузки; при смене брокера переподключается.
  void applySettings(const Settings& settings);

  bool enabled() const { return enabled_; }
  bool connected() { return client_.connected(); }
  const char* stateName();
  uint32_t publishedCount() const { return publishedCount_; }
  const String& deviceId() const { return deviceId_; }
  const String& host() const { return host_; }
  uint16_t port() const { return port_; }
  uint32_t messageTtl() const { return defaultTtlSec_; }
  uint8_t messageAtNight() const { return defaultPrio_; }

  // Вызывается PubSubClient (уже в контексте loop()).
  void onMessage(char* topic, uint8_t* payload, unsigned int length);

 private:
  WiFiClient net_;
  PubSubClient client_{net_};

  Settings* settings_ = nullptr;
  WifiService* wifi_ = nullptr;
  WeatherService* weather_ = nullptr;
  TimeService* time_ = nullptr;
  MessageService* messages_ = nullptr;

  bool enabled_ = false;
  String host_;
  uint16_t port_ = 1883;
  String user_;
  String password_;
  String baseTopic_ = "clockvfd";
  String deviceId_;
  String statusTopic_;
  String stateTopic_;
  // Command- и state-топики для number/switch обязаны быть разными: если
  // публиковать состояние в тот же топик, на который подписан onMessage,
  // брокер возвращает устройству его же сообщение — получается бесконечный
  // цикл «принял значение → опубликовал его заново».
  String ttlStateTopic_;
  String prioStateTopic_;

  uint32_t nextAttemptAt_ = 0;
  uint32_t retryDelayMs_ = 5000;
  uint32_t lastStateAt_ = 0;
  uint32_t lastWeatherStamp_ = 0;
  uint32_t publishedCount_ = 0;
  uint8_t discoveryIndex_ = 0;
  bool discoveryDone_ = false;

  // Диагностика связи: считаем обрывы и успешные подключения с момента старта.
  // Обрывы публикуются в HA (sensor disconnects), чтобы отличать мигание
  // unavailable от реальных перезагрузок (boot_count).
  bool wasConnected_ = false;
  uint32_t connects_ = 0;
  uint32_t disconnects_ = 0;

  // Параметры для сообщений из HA (управляются сущностями number/switch в GUI).
  uint32_t defaultTtlSec_ = 60;
  uint8_t defaultPrio_ = 0;

  void connect();
  void subscribeCommands();
  void publishDiscovery();
  void publishSensorConfig(uint8_t index);
  void publishTextConfig();
  void publishButtonConfig();
  void publishNumberConfig();
  void publishSwitchConfig();
  void publishConfig(const char* component, const char* object, const String& payload);
  void publishState();
  void publishDisplayState();
  void publishConfigState();

  String baseTopic(const char* suffix) const;
  String configurationUrl() const;
};
