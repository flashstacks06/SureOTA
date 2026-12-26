// Actualizar sin internet: una página en el equipo donde se suben manifest.json y el .bin.
// Es también el ejemplo de cómo usar SureOTA con cualquier otro medio (MQTT, BLE, SD): offer(), beginWrite(), write(), endWrite().
// La firma se exige igual: la contraseña de la página no basta para instalar algo tuyo.
#include <SureOTA.h>
#if defined(ESP8266)
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>
using Servidor = ESP8266WebServer;
#else
#include <WebServer.h>
#include <WiFi.h>
using Servidor = WebServer;
#endif
#if __has_include("ota_key.h")
#include "ota_key.h"
#else
#error "Falta ota_key.h: guarda este ejemplo en tu carpeta y crea la llave con: sureota.py create-key mi-producto --out CARPETA_DEL_SKETCH/ota_key.h"
#endif

const char* USUARIO = "admin";
const char* CLAVE = "";  // obligatoria: vacía, el portal no se enciende

SureOTA ota;
Servidor web(80);
sureota::Error resultado = sureota::Error::NotReady;

const char PAGINA[] PROGMEM = R"HTML(<!doctype html><html lang="es"><meta charset="utf-8">
<meta name="viewport" content="width=device-width"><title>Actualizar</title>
<style>
body{font:16px system-ui,sans-serif;max-width:26rem;margin:3rem auto;padding:0 1rem;color:#10212e;background:#fff}
label{display:block;margin:1rem 0;font-weight:600}
input{display:block;margin-top:.4rem;font:inherit;font-weight:400;max-width:100%}
button{font:inherit;font-weight:600;padding:.7rem 1.4rem;border:0;border-radius:.6rem;background:#0b6bcb;color:#fff}
button:disabled{background:#4a5a67}
</style>
<h1>Actualizar</h1>
<label>manifest.json <input id="m" type="file" accept=".json"></label>
<label>Archivo .bin <input id="b" type="file" accept=".bin"></label>
<button id="i">Instalar</button><p id="r" role="status"></p>
<script>
const $ = id => document.getElementById(id);
$("i").onclick = async () => {
  const m = $("m").files[0], b = $("b").files[0];
  if (!m || !b) return $("r").textContent = "Elige los dos archivos.";
  $("i").disabled = true;
  $("r").textContent = "Instalando...";
  try {
    const h = {"X-SureOTA": "1"};
    let r = await fetch("/manifiesto", {method: "POST", headers: {...h, "Content-Type": "application/json"}, body: await m.text()});
    if (r.ok) {
      const f = new FormData();
      f.append("bin", b);
      r = await fetch("/firmware", {method: "POST", headers: h, body: f});
    }
    $("r").textContent = r.ok ? "Instalada. El equipo se reinicia." : "No se instaló: " + await r.text();
  } catch { $("r").textContent = "Se perdió la conexión con el equipo."; }
  $("i").disabled = false;
};
</script></html>)HTML";

// La cabecera propia impide que otra página abierta en el navegador mande peticiones con la sesión del usuario.
bool permitido() { return web.authenticate(USUARIO, CLAVE) && web.header("X-SureOTA") == "1"; }

void responder(sureota::Error e) { web.send(e == sureota::Error::Ok ? 200 : 400, "text/plain", sureota::errorText(e)); }

void recibir() {
  HTTPUpload& u = web.upload();
  if (u.status == UPLOAD_FILE_START) resultado = permitido() ? ota.beginWrite() : sureota::Error::Busy;
  else if (resultado != sureota::Error::Ok) return;
  else if (u.status == UPLOAD_FILE_WRITE) resultado = ota.write(u.buf, u.currentSize);
  else if (u.status == UPLOAD_FILE_END) resultado = ota.endWrite();
  else if (u.status == UPLOAD_FILE_ABORTED) {
    ota.abortWrite();
    resultado = sureota::Error::Cancelled;
  }
}

void setup() {
  Serial.begin(115200);
#if defined(ESP8266)
  LittleFS.begin();  // antes que ota.begin(): ahí se guarda el estado
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("TU_RED", "TU_CLAVE");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_KEY_MI_PRODUCTO};
  c.healthy = [] { return WiFi.status() == WL_CONNECTED; };  // sin manifestUrl, esto es lo que confirma la versión nueva
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
  if (!CLAVE[0]) {
    Serial.println("Pon una CLAVE para encender el portal.");
    return;
  }

  static const char* cabeceras[] = {"X-SureOTA"};
  web.collectHeaders(cabeceras, (size_t)1);
  web.on("/", HTTP_GET, [] {
    if (!web.authenticate(USUARIO, CLAVE)) return web.requestAuthentication();
    web.send_P(200, "text/html", PAGINA);
  });
  web.on("/manifiesto", HTTP_POST, [] {
    if (!permitido()) return web.send(403, "text/plain", "prohibido");
    String m = web.arg("plain");
    responder(ota.offer(m.c_str(), m.length()));
  });
  web.on("/firmware", HTTP_POST, [] {
    if (!permitido()) return web.send(403, "text/plain", "prohibido");
    responder(resultado);
    resultado = sureota::Error::NotReady;
    delay(500);  // que la respuesta alcance a salir antes de que handle() reinicie
  }, recibir);
  web.begin();
}

void loop() {
  web.handleClient();
  ota.handle();
}
