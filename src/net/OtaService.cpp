#include "net/OtaService.h"

#include <Arduino.h>
#include <ArduinoOTA.h>

#include "config/Settings.h"
#include "display/Display.h"

void OtaService::begin(const Settings& settings, Display& display) {
  display_ = &display;
  ArduinoOTA.setHostname(settings.hostname.c_str());

  ArduinoOTA.onStart([this]() {
    if (display_) {
      display_->otaStart();
    }
  });
  ArduinoOTA.onProgress([this](unsigned int progress, unsigned int total) {
    if (display_) {
      display_->otaProgress(progress, total);
    }
  });
  ArduinoOTA.onEnd([this]() {
    if (display_) {
      display_->otaEnd(true);
    }
  });
  ArduinoOTA.onError([this](ota_error_t error) {
    Serial.printf("[ota] error %u\n", static_cast<unsigned>(error));
    if (display_) {
      display_->otaEnd(false);
    }
  });

  ArduinoOTA.begin();
  Serial.printf("[ota] ready: %s.local\n", settings.hostname.c_str());
}

void OtaService::tick() { ArduinoOTA.handle(); }
