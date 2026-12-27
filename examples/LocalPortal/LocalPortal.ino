// Update without internet: a page on the device where you upload manifest.json and the .bin.
// It also shows how to use SureOTA with any other transport (MQTT, BLE, SD): offer(), beginWrite(), write(), endWrite().
// The signature is still required: the page password alone is not enough to install anything.
#include <SureOTA.h>
#if defined(ESP8266)
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
using HttpServer = ESP8266WebServer;
#else
#include <WebServer.h>
#include <WiFi.h>
using HttpServer = WebServer;
#endif
#if __has_include("ota_key.h")
#include "ota_key.h"
#else
#error "ota_key.h is missing: save this example to your own folder and create the key with: sureota.py create-key my-product --out SKETCH_FOLDER/ota_key.h"
#endif

const char* USER = "admin";
const char* PASSWORD = "";  // required: while empty, the portal stays off

SureOTA ota;
HttpServer web(80);
sureota::Error result = sureota::Error::NotReady;

const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width"><title>Update</title>
<style>
body{font:16px system-ui,sans-serif;max-width:26rem;margin:3rem auto;padding:0 1rem;color:#10212e;background:#fff}
label{display:block;margin:1rem 0;font-weight:600}
input{display:block;margin-top:.4rem;font:inherit;font-weight:400;max-width:100%}
button{font:inherit;font-weight:600;padding:.7rem 1.4rem;border:0;border-radius:.6rem;background:#0b6bcb;color:#fff}
button:disabled{background:#4a5a67}
</style>
<h1>Update</h1>
<label>manifest.json <input id="m" type="file" accept=".json"></label>
<label>.bin file <input id="b" type="file" accept=".bin"></label>
<button id="i">Install</button><p id="r" role="status"></p>
<script>
const $ = id => document.getElementById(id);
$("i").onclick = async () => {
  const m = $("m").files[0], b = $("b").files[0];
  if (!m || !b) return $("r").textContent = "Choose both files.";
  $("i").disabled = true;
  $("r").textContent = "Installing...";
  try {
    const h = {"X-SureOTA": "1"};
    let r = await fetch("/manifest", {method: "POST", headers: {...h, "Content-Type": "application/json"}, body: await m.text()});
    if (r.ok) {
      const f = new FormData();
      f.append("bin", b);
      r = await fetch("/firmware", {method: "POST", headers: h, body: f});
    }
    $("r").textContent = r.ok ? "Installed. The device restarts." : "Not installed: " + await r.text();
  } catch { $("r").textContent = "Lost the connection to the device."; }
  $("i").disabled = false;
};
</script></html>)HTML";

// The custom header stops another page open in the browser from sending requests with the user's session.
bool allowed() { return web.authenticate(USER, PASSWORD) && web.header("X-SureOTA") == "1"; }

void reply(sureota::Error e) { web.send(e == sureota::Error::Ok ? 200 : 400, "text/plain", sureota::errorText(e)); }

void receive() {
  HTTPUpload& u = web.upload();
  if (u.status == UPLOAD_FILE_START) result = allowed() ? ota.beginWrite() : sureota::Error::Busy;
  else if (result != sureota::Error::Ok) return;
  else if (u.status == UPLOAD_FILE_WRITE) result = ota.write(u.buf, u.currentSize);
  else if (u.status == UPLOAD_FILE_END) result = ota.endWrite();
  else if (u.status == UPLOAD_FILE_ABORTED) {
    ota.abortWrite();
    result = sureota::Error::Cancelled;
  }
}

void setup() {
  Serial.begin(115200);
#if defined(ESP8266)
  LittleFS.begin();  // before ota.begin(): the state is stored there
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.keys = {OTA_KEY_MY_PRODUCT};
  c.healthy = [] { return WiFi.status() == WL_CONNECTED; };  // with no manifestUrl, this is what confirms the new version
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) {
    Serial.printf("OTA: %s\n", sureota::errorText(e));
    return;  // loop() keeps calling handle() to watch the boot
  }
  if (!PASSWORD[0]) {
    Serial.println("Set a PASSWORD to turn the portal on.");
    return;
  }

  static const char* headers[] = {"X-SureOTA"};
  web.collectHeaders(headers, (size_t)1);
  web.on("/", HTTP_GET, [] {
    if (!web.authenticate(USER, PASSWORD)) return web.requestAuthentication();
    web.send_P(200, "text/html", PAGE);
  });
  web.on("/manifest", HTTP_POST, [] {
    if (!allowed()) return web.send(403, "text/plain", "forbidden");
    String m = web.arg("plain");
    reply(ota.offer(m.c_str(), m.length()));
  });
  web.on("/firmware", HTTP_POST, [] {
    if (!allowed()) return web.send(403, "text/plain", "forbidden");
    reply(result);
    result = sureota::Error::NotReady;
    delay(500);  // let the reply go out before handle() restarts
  }, receive);
  web.begin();
}

void loop() {
  web.handleClient();
  ota.handle();
}
