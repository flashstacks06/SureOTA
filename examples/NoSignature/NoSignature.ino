// The shortest way to start: no keys. For testing on your own network.
// WARNING: without signatures, whoever controls the server or the network can install anything on the board.
// 1. Set your Wi-Fi and your computer's address. Flash by cable once.
// 2. Change "1.0.0" to "1.1.0". In the Arduino IDE: Sketch > Export Compiled Binary.
// 3. In the sketch folder: python3 PATH/SureOTA/tools/sureota.py send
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

SureOTA ota;

void setup() {
  Serial.begin(115200);
#if defined(ESP8266) || defined(ARDUINO_ARCH_RP2040)
  LittleFS.begin();  // before ota.begin(): the state is stored there
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.allowUnsigned = true;
  c.manifestUrl = "http://YOUR_COMPUTER_IP:8000/manifest.json";
  c.allowInsecure = true;  // allows http://
  c.checkEveryMs = 30000;  // for testing; the default is 6 hours
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
}
