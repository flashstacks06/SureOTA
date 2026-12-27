// Reports a new version and installs it only when someone presses the button (BOOT on most boards).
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

const int BUTTON = 0;  // BOOT on ESP32, S2, S3 and most ESP8266 boards; on C3 and C6 it is usually GPIO 9
static const char* ROOT_CA = nullptr;  // your server's root certificate (PEM)

SureOTA ota;
bool available = false;

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON, INPUT_PULLUP);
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
  c.autoInstall = false;
  c.onEvent = [](sureota::Event e, sureota::Error) {
    if (e == sureota::Event::Available) {
      available = true;
      Serial.printf("Version %s is available. Press the button to install it.\n", ota.package().version.c_str());
    } else if (e == sureota::Event::NoUpdate) {
      available = false;
    }
  };
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
  if (available && digitalRead(BUTTON) == LOW) {
    available = false;
    sureota::Error e = ota.install();  // when done, handle() restarts
    if (e != sureota::Error::Ok) Serial.printf("Not installed: %s\n", sureota::errorText(e));
  }
}
