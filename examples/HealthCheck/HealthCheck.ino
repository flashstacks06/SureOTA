// You decide when the new version "works": here, after the sensor gives 10 good readings in a row.
// If confirm() is not called within 5 minutes, the ESP32 goes back to the previous version. The ESP8266 cannot.
#include <SureOTA.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#else
#if defined(ARDUINO_ARCH_RP2040)
#include <LittleFS.h>
#endif
#include <WiFi.h>
#endif
#if __has_include("ota_key.h")
#include "ota_key.h"
#else
#error "ota_key.h is missing: save this example to your own folder and create the key with: sureota.py create-key my-product --out SKETCH_FOLDER/ota_key.h"
#endif

static const char* ROOT_CA = nullptr;  // your server's root certificate (PEM)

SureOTA ota;
int good = 0;

bool readSensor() { return analogRead(A0) > 0; }  // replace this with your real check

void setup() {
  Serial.begin(115200);
#if defined(ESP8266) || defined(ARDUINO_ARCH_RP2040)
  LittleFS.begin();  // before ota.begin(): the state is stored there
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.keys = {OTA_KEY_MY_PRODUCT};
  c.manifestUrl = "https://example.com/ota/manifest.json";
  c.caCert = ROOT_CA;
  c.manualConfirm = true;
  c.trialMs = 5UL * 60 * 1000;
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();

  static uint32_t last = 0;
  if (!ota.onTrial() || millis() - last < 1000) return;
  last = millis();
  good = readSensor() ? good + 1 : 0;
  if (good >= 10 && ota.confirm() == sureota::Error::Ok) Serial.println("Version confirmed");
}
