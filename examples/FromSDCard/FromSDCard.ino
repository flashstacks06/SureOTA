// Update without a network, from an SD card. Copy what is in publish/ to the root of the card:
// manifest.json and the .bin, renamed to firmware.bin. The signature is checked just as over the internet.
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
#include <SD.h>
#include <SPI.h>

const int CS_PIN = SS;  // change it to match your reader

SureOTA ota;

sureota::Error installFromSD() {
  File m = SD.open("/manifest.json", "r");
  if (!m) return sureota::Error::NoMatch;
  String manifest = m.readString();
  m.close();
  sureota::Error e = ota.offer(manifest.c_str(), manifest.length());
  if (e != sureota::Error::Ok) return e;  // e.g. up_to_date: the card holds the version already installed

  File f = SD.open("/firmware.bin", "r");
  if (!f) return sureota::Error::NoMatch;
  e = ota.beginWrite();
  uint8_t block[512];
  while (e == sureota::Error::Ok && f.available()) {
    int n = f.read(block, sizeof block);
    if (n <= 0) break;
    e = ota.write(block, n);
  }
  f.close();
  return e == sureota::Error::Ok ? ota.endWrite() : e;
}

void setup() {
  Serial.begin(115200);
#if defined(ESP8266) || defined(ARDUINO_ARCH_RP2040)
  LittleFS.begin();  // before ota.begin(): the state is stored there
#endif

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.keys = {OTA_KEY_MY_PRODUCT};
  c.healthy = [] { return true; };  // change this: with no network, this is what confirms the new version
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) {
    Serial.printf("OTA: %s\n", sureota::errorText(e));
    return;
  }
  if (SD.begin(CS_PIN)) Serial.printf("SD card: %s\n", sureota::errorText(installFromSD()));
}

void loop() {
  ota.handle();  // confirms the new version and restarts after installing
}
