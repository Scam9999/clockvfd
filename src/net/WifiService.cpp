#include "net/WifiService.h"

#include <ESP8266WiFi.h>

#include "display/Display.h"

namespace {
constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kReconnectIntervalMs = 15000;
}  // namespace

void WifiService::begin(const Settings& settings, Display& display) {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setHostname(settings.hostname.c_str());

  if (!settings.hasWifi()) {
    startAp(display);
    return;
  }

  WiFi.mode(WIFI_STA);
  display.message("Подключение к", settings.wifiSsid);
  if (connectSta(settings, display)) {
    display.message("Wi-Fi подключён", WiFi.localIP().toString());
    Serial.printf("[wifi] connected: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("[wifi] connect failed, starting AP");
    startAp(display);
  }
}

void WifiService::tick() {
  if (mode_ == Mode::Ap) {
    dns_.processNextRequest();
    return;
  }

  if (WiFi.status() == WL_CONNECTED) {
    return;
  }
  if (millis() - lastReconnect_ < kReconnectIntervalMs) {
    return;
  }
  lastReconnect_ = millis();
  Serial.println("[wifi] reconnecting...");
  WiFi.reconnect();
}

String WifiService::ip() const {
  return isSta() ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
}

String WifiService::ssid() const { return isSta() ? WiFi.SSID() : apSsid_; }

int WifiService::rssi() const { return isSta() ? WiFi.RSSI() : 0; }

bool WifiService::connectSta(const Settings& settings, Display& display) {
  (void)display;
  if (settings.hasWifiPassword()) {
    WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());
  } else {
    WiFi.begin(settings.wifiSsid.c_str());
  }

  const uint32_t started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < kConnectTimeoutMs) {
    delay(250);
  }

  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }
  mode_ = Mode::Sta;
  lastReconnect_ = millis();
  return true;
}

void WifiService::startAp(Display& display) {
  WiFi.disconnect(true);
  // AP+STA: STA нужен только для сканирования сетей на странице настроек.
  WiFi.mode(WIFI_AP_STA);

  uint8_t mac[6] = {0};
  WiFi.macAddress(mac);
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  apSsid_ = String("ClockVFD-") + suffix;

  const bool ok = WiFi.softAP(apSsid_.c_str());
  dns_.start(53, "*", WiFi.softAPIP());
  mode_ = Mode::Ap;

  Serial.printf("[wifi] AP %s: %s\n", apSsid_.c_str(), ok ? "started" : "failed");
  display.message(String("AP: ") + apSsid_, WiFi.softAPIP().toString());
}
