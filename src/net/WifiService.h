#pragma once

#include <Arduino.h>
#include <DNSServer.h>

#include "config/Settings.h"

class Display;

class WifiService {
 public:
  void begin(const Settings& settings, Display& display);
  void tick();

  bool isSta() const { return mode_ == Mode::Sta; }
  String ip() const;
  String ssid() const;
  const String& apSsid() const { return apSsid_; }
  int rssi() const;
  const char* modeName() const { return isSta() ? "STA" : "AP"; }

 private:
  enum class Mode { Sta, Ap };

  Mode mode_ = Mode::Ap;
  String apSsid_;
  DNSServer dns_;
  uint32_t lastReconnect_ = 0;

  bool connectSta(const Settings& settings, Display& display);
  void startAp(Display& display);
};
