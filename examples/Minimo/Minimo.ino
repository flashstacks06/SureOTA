// Lo mínimo: revisa un manifiesto cada 6 horas, instala lo que esté bien firmado y se regresa solo si falla.
// 1. python3 tools/sureota.py create-key mi-producto --out examples/Minimo/ota_key.h
// 2. Pon tu Wi-Fi, tu dirección y el certificado raíz de tu servidor.
#include <SureOTA.h>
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

// Certificado raíz con el que se comprueba tu servidor (PEM).
static const char* RAIZ = nullptr;

SureOTA ota;

void setup() {
  Serial.begin(115200);
#if defined(ESP8266)
  LittleFS.begin();  // antes que ota.begin(): ahí se guarda el estado
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("TU_RED", "TU_CLAVE");
  configTime(0, 0, "pool.ntp.org");  // el ESP8266 necesita la hora para comprobar el certificado

  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_KEY_MI_PRODUCTO};
  c.manifestUrl = "https://ejemplo.com/ota/manifest.json";
  c.caCert = RAIZ;
  c.onEvent = [](sureota::Event e, sureota::Error err) { Serial.printf("OTA: evento %d, %s\n", (int)e, sureota::errorText(err)); };
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
}
