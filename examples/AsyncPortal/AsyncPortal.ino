// Same browser update page as LocalPortal, on ESPAsyncWebServer. ESP32 family only.
// Install first: "ESP Async WebServer" 3.12.1 or newer and "Async TCP", both by ESP32Async
// (PlatformIO: lib_deps = ESP32Async/ESPAsyncWebServer@^3.12.1).
// 1. Set your Wi-Fi and a PASSWORD, and flash by cable once.
// 2. Change "1.0.0" to "1.1.0", export the .bin, open http://DEVICE_IP/update and upload it.
// In loop() call portal.handle() INSTEAD of ota.handle(): the server runs in another task.
// WARNING: unsigned, anyone with the password can install anything. To require signatures, replace
// allowUnsigned with c.keys; the page then asks for manifest.json too.
#include <SureOTAAsyncPortal.h>
#include <WiFi.h>

const char* PASSWORD = "";  // required: while empty, the portal stays off

SureOTA ota;
SureOTAAsyncPortal portal(ota);
AsyncWebServer web(80);

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.allowUnsigned = true;
  c.healthy = [] { return WiFi.status() == WL_CONNECTED; };  // with no manifestUrl, this is what confirms the new version
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
  // Optional, all off by default: setTitle, setAccent, setUrlMode, setFilesystemMode, allowNoPassword, setEnabled.
  // onEvent and onProgress run in the server's task during an upload: keep them short.
  if (portal.begin(web, "admin", PASSWORD)) web.begin();
  else Serial.println("Set a PASSWORD to turn the portal on.");
}

void loop() {
  static bool shown = false;
  if (!shown && WiFi.status() == WL_CONNECTED) {
    shown = true;
    Serial.printf("Version %s. Open http://%s/update\n", ota.version().c_str(), WiFi.localIP().toString().c_str());
  }
  portal.handle();  // not ota.handle()
}
