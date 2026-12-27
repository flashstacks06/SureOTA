#include "../SureOTAPanel.h"
#if defined(ARDUINO) && (defined(ESP32) || defined(ESP8266) || defined(SUREOTA_PICO))

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#define SUREOTA_WIFI 1
#elif defined(SUREOTA_PICO)
#include <LittleFS.h>
#include <WiFi.h>
#define SUREOTA_WIFI 1
#else
#include <Preferences.h>
#include <esp_system.h>
#if ESP_ARDUINO_VERSION_MAJOR < 3
#define SUREOTA_WIFI 1
#else
#include <soc/soc_caps.h>
#if defined(SOC_WIFI_SUPPORTED) && SOC_WIFI_SUPPORTED
#define SUREOTA_WIFI 1
#endif
#endif
#ifdef SUREOTA_WIFI
#include <WiFi.h>
#endif
#endif

namespace sureota {

uint32_t ArduinoLink::millis() { return ::millis(); }
#if defined(SUREOTA_PICO)
uint32_t ArduinoLink::freeHeap() { return rp2040.getFreeHeap(); }
uint32_t ArduinoLink::random() { return rp2040.hwrand32(); }
#else
uint32_t ArduinoLink::freeHeap() { return ESP.getFreeHeap(); }
#endif

int ArduinoLink::rssi() {
#ifdef SUREOTA_WIFI
  return WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
#else
  return 0;
#endif
}

int ArduinoLink::post(const std::string& url, const std::string& body, const std::string& secret, const std::string& code) {
  return http.post(url, body, {{"Authorization", "Bearer " + secret}, {"X-SureOTA-Code", code}});
}

#if defined(ESP8266) || defined(SUREOTA_PICO)
static const char SECRET_FILE[] = "/sureota-panel.txt";
#if defined(ESP8266)
uint32_t ArduinoLink::random() { return ESP.random(); }
#endif
bool ArduinoLink::loadSecret(std::string& s) {
  LittleFS.setConfig(LittleFSConfig(false));  // nunca formatea
  if (!LittleFS.begin()) return false;
  File f = LittleFS.open(SECRET_FILE, "r");
  s = f ? f.readString().c_str() : "";
  return true;
}
bool ArduinoLink::saveSecret(const std::string& s) {
  File f = LittleFS.open(SECRET_FILE, "w");
  return f && f.write((const uint8_t*)s.data(), s.size()) == s.size();
}
#else
uint32_t ArduinoLink::random() { return esp_random(); }
bool ArduinoLink::loadSecret(std::string& s) {
  Preferences p;
  if (!p.begin("sureota", false)) return false;
  s = p.isKey("panel") ? p.getString("panel").c_str() : "";
  p.end();
  return true;
}
bool ArduinoLink::saveSecret(const std::string& s) {
  Preferences p;
  if (!p.begin("sureota", false)) return false;
  bool ok = p.putString("panel", s.c_str()) == s.size();
  p.end();
  return ok;
}
#endif

}  // namespace sureota

sureota::Error SureOTAPanel::begin(const SureOTAPanelConfig& c) {
  link.http.caCert = c.caCert;
  link.http.allowInsecure = c.allowInsecure;
  link.http.timeoutMs = c.httpTimeoutMs;
  link.http.tlsRxBuffer = c.tlsRxBuffer;
  return sureota::Reporter::begin(c);
}
#endif
