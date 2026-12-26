// Actualizar sin internet: una página en el equipo donde se suben manifest.json y el .bin.
// Es también el ejemplo de cómo usar OtaFirme con cualquier otro medio (MQTT, BLE, SD): offer(), beginWrite(), write(), endWrite().
// La firma se exige igual: la contraseña de la página no basta para instalar algo tuyo.
#include <OtaFirme.h>
#if defined(ESP8266)
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
using Servidor = ESP8266WebServer;
#else
#include <WebServer.h>
#include <WiFi.h>
using Servidor = WebServer;
#endif
#include "ota_llave.h"

const char* USUARIO = "admin";
const char* CLAVE = "";  // obligatoria: vacía, el portal no se enciende

OtaFirme ota;
Servidor web(80);
otafirme::Error resultado = otafirme::Error::NotReady;

const char PAGINA[] PROGMEM = R"HTML(<!doctype html><html lang="es"><meta charset="utf-8">
<meta name="viewport" content="width=device-width"><title>Actualizar</title>
<h1>Actualizar</h1>
<p><label>manifest.json <input id="m" type="file"></label></p>
<p><label>Archivo .bin <input id="b" type="file"></label></p>
<button id="i">Instalar</button><p id="r" role="status"></p>
<script>
const $ = id => document.getElementById(id);
$("i").onclick = async () => {
  const m = $("m").files[0], b = $("b").files[0];
  if (!m || !b) return $("r").textContent = "Elige los dos archivos.";
  $("i").disabled = true;
  $("r").textContent = "Instalando...";
  try {
    const h = {"X-OtaFirme": "1"};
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
bool permitido() { return web.authenticate(USUARIO, CLAVE) && web.header("X-OtaFirme") == "1"; }

void responder(otafirme::Error e) { web.send(e == otafirme::Error::Ok ? 200 : 400, "text/plain", otafirme::errorText(e)); }

void recibir() {
  HTTPUpload& u = web.upload();
  if (u.status == UPLOAD_FILE_START) resultado = permitido() ? ota.beginWrite() : otafirme::Error::Busy;
  else if (resultado != otafirme::Error::Ok) return;
  else if (u.status == UPLOAD_FILE_WRITE) resultado = ota.write(u.buf, u.currentSize);
  else if (u.status == UPLOAD_FILE_END) resultado = ota.endWrite();
  else if (u.status == UPLOAD_FILE_ABORTED) {
    ota.abortWrite();
    resultado = otafirme::Error::Cancelled;
  }
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin("TU_RED", "TU_CLAVE");

  OtaFirmeConfig c;
  c.identity = OTAFIRME_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_LLAVE_MI_PRODUCTO};
  c.healthy = [] { return WiFi.status() == WL_CONNECTED; };  // sin manifestUrl, esto es lo que confirma la versión nueva
  otafirme::Error e = ota.begin(c);
  if (e != otafirme::Error::Ok) Serial.printf("OTA: %s\n", otafirme::errorText(e));
  if (!CLAVE[0]) {
    Serial.println("Pon una CLAVE para encender el portal.");
    return;
  }

  static const char* cabeceras[] = {"X-OtaFirme"};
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
    resultado = otafirme::Error::NotReady;
    delay(500);  // que la respuesta alcance a salir antes de que handle() reinicie
  }, recibir);
  web.begin();
}

void loop() {
  web.handleClient();
  ota.handle();
}
