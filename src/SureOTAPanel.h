// Opcional: avisa a SureOTA Pro el estado de este equipo.
#pragma once
#include "SureOTA.h"
#include "sureota/reporter.h"

#if defined(ARDUINO) && (defined(ESP32) || defined(ESP8266) || defined(SUREOTA_PICO))

struct SureOTAPanelConfig : sureota::ReportConfig {
  const char* caCert = nullptr;
  bool allowInsecure = false;
  uint32_t httpTimeoutMs = 8000;  // el aviso detiene loop() mientras se manda
  int tlsRxBuffer = 16384;        // solo ESP8266 y Pico
};

namespace sureota {
class ArduinoLink : public Link {
 public:
  HttpSource http;
  uint32_t millis() override;
  uint32_t random() override;
  bool loadSecret(std::string& s) override;
  bool saveSecret(const std::string& s) override;
  int post(const std::string& url, const std::string& body, const std::string& secret, const std::string& code) override;
  int rssi() override;
  uint32_t freeHeap() override;
};
struct PanelParts {
  ArduinoLink link;
};
}  // namespace sureota

class SureOTAPanel : private sureota::PanelParts, public sureota::Reporter {
 public:
  explicit SureOTAPanel(SureOTA& ota) : sureota::Reporter(ota, link) {}
  sureota::Error begin(const SureOTAPanelConfig& c);
};
#endif
