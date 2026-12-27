// Updates from SureOTA Pro, which also shows each device's version and which ones are online.
// The panel gives you the manifest address and the registration code in the Products section.
#include <SureOTAPanel.h>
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

static const char* ROOT_CA = nullptr;  // your panel's root certificate (PEM)

SureOTA ota;
SureOTAPanel panel(ota);

void setup() {
  Serial.begin(115200);
#if defined(ESP8266) || defined(ARDUINO_ARCH_RP2040)
  LittleFS.begin();
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.keys = {OTA_KEY_MY_PRODUCT};
  c.manifestUrl = "https://panel.example.com/ota/my-product/board-v1/stable/manifest.json";
  c.caCert = ROOT_CA;
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) {
    Serial.printf("OTA: %s\n", sureota::errorText(e));
    return;  // loop() keeps calling handle() to watch the boot
  }

  SureOTAPanelConfig p;
  p.url = "https://panel.example.com";
  p.code = "PRODUCT_CODE";
  p.caCert = ROOT_CA;
  e = panel.begin(p);  // always after ota.begin()
  if (e != sureota::Error::Ok) Serial.printf("Panel: %s\n", sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
  if (WiFi.status() == WL_CONNECTED) panel.handle();  // after ota.handle()
}
