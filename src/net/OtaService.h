#pragma once

class Settings;
class Display;

class OtaService {
 public:
  void begin(const Settings& settings, Display& display);
  void tick();

 private:
  Display* display_ = nullptr;
};
