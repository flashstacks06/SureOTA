// The options a product usually needs: channels, health, not interrupting work, progress, files and events.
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
bool busy = false;   // for example, a motor running
bool sensorOk = true;    // whatever "works" means for your product

void onOtaEvent(sureota::Event e, sureota::Error err) {
  using sureota::Event;
  switch (e) {
    case Event::Available: Serial.printf("Version %s available: %s\n", ota.package().version.c_str(), ota.package().notes.c_str()); break;
    case Event::NoUpdate: Serial.printf("Nothing to install (%s)\n", sureota::errorText(err)); break;
    case Event::Installing: Serial.println("Installing..."); break;
    case Event::Installed: Serial.println("Installed"); break;
    case Event::Failed: Serial.printf("Failed: %s, HTTP %d\n", sureota::errorText(err), ota.httpStatus()); break;
    case Event::Confirmed: Serial.println("The new version works"); break;
    case Event::Reverted: Serial.println("The new version failed: back to the previous one"); break;
  }
}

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
  c.keys = {OTA_KEY_MY_PRODUCT};  // up to 4: add the next one here to rotate keys
  c.manifestUrl = "https://example.com/ota/manifest.json";
  c.caCert = ROOT_CA;
  c.headers = {{"Authorization", "Bearer DEVICE_TOKEN"}};
  c.channel = "beta";
  c.checkEveryMs = 60UL * 60 * 1000;
  // c.allowFilesystem = true;  // only if you have a plan to recover the files
  c.healthy = [] { return sensorOk && WiFi.status() == WL_CONNECTED; };
  c.canInstall = [] { return !busy; };
  c.feed = [] { yield(); };  // if you use a watchdog, feed it here
  c.onProgress = [](uint32_t done, uint32_t total) {
    static int last = -1;
    int p = (int)((uint64_t)done * 100 / total);
    if (p / 10 != last) Serial.printf("%d%%\n", p);
    last = p / 10;
  };
  c.onEvent = onOtaEvent;
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) {
    Serial.printf("OTA: %s\n", sureota::errorText(e));
    return;  // loop() keeps calling handle() to watch the boot
  }
}

void loop() {
  ota.handle();
}
