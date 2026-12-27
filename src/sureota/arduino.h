// ESP32 (todas sus variantes), ESP8266 y Raspberry Pi Pico W / Pico 2 W con Arduino.
#pragma once
// El núcleo de earlephilhower (RP2040 y RP2350). El oficial de Arduino (Mbed) define la misma arquitectura y no sirve.
#if defined(ARDUINO_ARCH_RP2040) && !defined(ARDUINO_ARCH_MBED)
#define SUREOTA_PICO 1
#endif
// Los dos usan BearSSL y las mismas clases para TLS.
#if defined(ESP8266) || defined(SUREOTA_PICO)
#define SUREOTA_BEARSSL 1
#endif

#if defined(ARDUINO) && (defined(ESP32) || defined(ESP8266) || defined(SUREOTA_PICO))
#include <Arduino.h>
#if defined(ESP8266)
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#elif defined(SUREOTA_PICO)
#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFiClientSecure.h>
#else
#include <HTTPClient.h>
#if ESP_ARDUINO_VERSION_MAJOR >= 3
// Desde el núcleo 3 estas clases no dependen del Wi-Fi: sirven también por Ethernet y en chips sin Wi-Fi.
#include <NetworkClientSecure.h>
#else
#include <WiFiClientSecure.h>
#endif
#endif

#include <memory>

#include "engine.h"

namespace sureota {

#if defined(ESP32) && ESP_ARDUINO_VERSION_MAJOR >= 3
using NetClient = NetworkClient;
using NetClientSecure = NetworkClientSecure;
#else
using NetClient = WiFiClient;
#endif
#if defined(ESP32) && ESP_ARDUINO_VERSION_MAJOR < 3
using NetClientSecure = WiFiClientSecure;
#endif

class ArduinoFlash : public Flash {
 public:
  size_t capacity(Image image) override;
  bool begin(Image image, size_t size) override;
  bool write(const uint8_t* data, size_t len) override;
  bool finish() override;
  void abort() override;

#if defined(SUREOTA_PICO)
 private:
  // La imagen se escribe en LittleFS; el arranque la copia encima de la actual al reiniciar.
  File file_;
  uint32_t size_ = 0, done_ = 0;
  uint8_t head_[512] = {};  // lo que se revisa antes de dejarla lista: el principio,
  uint8_t mark_[24] = {};   // y la marca del chip y dónde está LittleFS (desde 0x2fe0)
  bool fits() const;
#elif defined(ESP8266)
 private:
  // El último byte se guarda hasta finish(): Update.end() activaría una imagen completa aunque la quisiéramos cancelar.
  uint32_t left_ = 0;
  uint8_t last_ = 0;
  bool fs_ = false;
#endif
};

class HttpSource : public Source {
 public:
  const char* caCert = nullptr;  // PEM; puede traer varios certificados seguidos. Debe seguir existiendo
  bool allowInsecure = false;    // permite http:// y https sin comprobar el certificado
  uint32_t timeoutMs = 15000;
  int tlsRxBuffer = 16384;
  std::vector<std::pair<std::string, std::string>> headers;  // solo se mandan al servidor del manifiesto
  std::string headersOrigin;

  Error open(const std::string& url, uint32_t offset, Opened& out) override;
  int read(uint8_t* buf, size_t max) override;
  void close() override;
  // Manda `body` (JSON). Devuelve el código HTTP, o 0 si no se pudo. No sigue redirecciones.
  int post(const std::string& url, const std::string& body, const std::vector<std::pair<std::string, std::string>>& extra);

 private:
  Error connect(const std::string& url);
#if defined(SUREOTA_BEARSSL)
  std::unique_ptr<BearSSL::X509List> ca_;
#endif
  std::unique_ptr<NetClient> client_;
  std::unique_ptr<HTTPClient> http_;
};

class ArduinoPlatform : public Platform {
 public:
  uint32_t millis() override;
  void sleep(uint32_t ms) override;
  uint32_t random() override;
  std::string deviceId() override;
  bool load(State& s) override;
  bool save(const State& s) override;
  bool pendingVerify() override;
  bool canRollback() override;
  bool markValid() override;
  void markInvalidAndRestart() override;
  void restart() override;
  void armDeadline(uint32_t ms);  // si se queda trabada a prueba, reinicia (y así se regresa)
};

}  // namespace sureota

struct SureOTAConfig : sureota::Config {
  const char* caCert = nullptr;
  bool allowInsecure = false;
  uint32_t httpTimeoutMs = 15000;
  int tlsRxBuffer = 16384;  // solo ESP8266 y Pico: se puede bajar si tu servidor admite fragmentos TLS chicos (MFLN)
  std::vector<std::pair<std::string, std::string>> headers;
};

namespace sureota {
// Base aparte para que existan antes que el motor, que guarda referencias a ellas.
struct ArduinoParts {
  ArduinoPlatform platform;
  ArduinoFlash flash;
  HttpSource source;
};
}  // namespace sureota

class SureOTA : private sureota::ArduinoParts, public sureota::Engine {
 public:
  SureOTA() : sureota::Engine(platform, flash, source) {}
  sureota::Error begin(const SureOTAConfig& c);
};
#endif
