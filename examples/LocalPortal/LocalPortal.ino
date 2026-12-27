// Update from the browser: open http://DEVICE_IP/update, choose the .bin and press Install. No internet or PC tool needed.
// 1. Set your Wi-Fi and a PASSWORD, and flash by cable once.
// 2. Change "1.0.0" to "1.1.0". In the Arduino IDE: Sketch > Export Compiled Binary. Upload the .ino.bin.
// WARNING: unsigned, anyone with the password can install anything. To require signatures, replace
// allowUnsigned with c.keys; the page then asks for manifest.json too.
#include <SureOTAPortal.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#else
#if defined(ARDUINO_ARCH_RP2040)
#include <LittleFS.h>
#endif
#include <WiFi.h>
#endif

const char* PASSWORD = "";  // required: while empty, the portal stays off

SureOTA ota;
SureOTAPortal portal(ota);
SureOTAWebServer web(80);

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
  c.healthy = [] { return WiFi.status() == WL_CONNECTED; };  // with no manifestUrl, this is what confirms the new version
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
  // Optional, all off by default:
  // portal.setTitle("My device");
  // portal.setAccent("#0f766e");
  // portal.setUrlMode(true);         // install from a URL. Needs c.caCert (https), or c.allowInsecure for http
  // portal.setFilesystemMode(true);  // also needs c.allowFilesystem. Installing erases the files, with no backup
  // portal.allowNoPassword = true;   // only on a network you trust: then anyone on it can install firmware
  // portal.setEnabled(false);        // turn it off and on at any time, for example with a button
  if (portal.begin(web, "admin", PASSWORD)) web.begin();
  else Serial.println("Set a PASSWORD to turn the portal on.");
}

void loop() {
  static bool shown = false;
  if (!shown && WiFi.status() == WL_CONNECTED) {
    shown = true;
    Serial.printf("Version %s. Open http://%s/update\n", ota.version().c_str(), WiFi.localIP().toString().c_str());
  }
  web.handleClient();
  ota.handle();
}
