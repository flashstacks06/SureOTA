// The minimum: checks a manifest every 6 hours, installs what is properly signed and rolls back by itself if it fails.
// 1. python3 tools/sureota.py create-key my-product --out examples/Minimal/ota_key.h
// 2. Set your Wi-Fi, your address and your server's root certificate.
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

// Root certificate used to check your server (PEM).
static const char* ROOT_CA = nullptr;

SureOTA ota;

void setup() {
  Serial.begin(115200);
#if defined(ESP8266) || defined(ARDUINO_ARCH_RP2040)
  LittleFS.begin();  // before ota.begin(): the state is stored there
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");  // the ESP8266 needs the time to check the certificate

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.keys = {OTA_KEY_MY_PRODUCT};
  c.manifestUrl = "https://example.com/ota/manifest.json";
  c.caCert = ROOT_CA;
  c.onEvent = [](sureota::Event e, sureota::Error err) { Serial.printf("OTA: event %d, %s\n", (int)e, sureota::errorText(err)); };
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) {
    Serial.printf("OTA: %s\n", sureota::errorText(e));
    return;  // loop() keeps calling handle() to watch the boot
  }
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
}
