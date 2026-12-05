#pragma once

#include <Arduino.h>
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266WebServer.h>

class Settings;
class WifiService;
class TimeService;
class WeatherService;
class Display;
class MqttService;
class MessageService;

class WebService {
 public:
  void begin(Settings& settings, WifiService& wifi, TimeService& time, WeatherService& weather,
             Display& display, MqttService& mqtt, MessageService& messages);
  void tick();

 private:
  ESP8266WebServer server_{80};
  ESP8266HTTPUpdateServer updater_;

  Settings* settings_ = nullptr;
  WifiService* wifi_ = nullptr;
  TimeService* time_ = nullptr;
  WeatherService* weather_ = nullptr;
  Display* display_ = nullptr;
  MqttService* mqtt_ = nullptr;
  MessageService* messages_ = nullptr;
  uint32_t rebootAt_ = 0;

  void handleRoot();
  void handleSave();
  void handleReset();
  void handleStatus();
  void handleDash();
  void handleScan();
  void handleMessage();
  void handleMessageClear();
  void handleNotFound();

  String renderPage(const String& error = "") const;
  String renderRebootPage(const String& message) const;
  String renderAppliedPage(const String& message) const;
  void sendError(const String& message);

  static String htmlEscape(const String& input);
  static bool validHostname(const String& name);
  static bool validTimezone(const String& value);
};
