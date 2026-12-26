// Actualizaciones desde SureOTA Pro, que además muestra qué versión tiene cada equipo y cuáles están en línea.
// El panel te da la dirección del manifiesto y el código de registro en la sección Productos.
#include <SureOTAPanel.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#else
#include <WiFi.h>
#endif
#if __has_include("ota_key.h")
#include "ota_key.h"
#else
#error "Falta ota_key.h: guarda este ejemplo en tu carpeta y crea la llave con: sureota.py create-key mi-producto --out CARPETA_DEL_SKETCH/ota_key.h"
#endif

static const char* RAIZ = nullptr;  // certificado raíz de tu panel (PEM)

SureOTA ota;
SureOTAPanel panel(ota);

void setup() {
  Serial.begin(115200);
#if defined(ESP8266)
  LittleFS.begin();
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("TU_RED", "TU_CLAVE");
  configTime(0, 0, "pool.ntp.org");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_KEY_MI_PRODUCTO};
  c.manifestUrl = "https://panel.ejemplo.com/ota/mi-producto/placa-v1/stable/manifest.json";
  c.caCert = RAIZ;
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));

  SureOTAPanelConfig p;
  p.url = "https://panel.ejemplo.com";
  p.code = "CODIGO_DEL_PRODUCTO";
  p.caCert = RAIZ;
  e = panel.begin(p);  // siempre después de ota.begin()
  if (e != sureota::Error::Ok) Serial.printf("Panel: %s\n", sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
  if (WiFi.status() == WL_CONNECTED) panel.handle();  // después de ota.handle()
}
