// Las opciones que suele necesitar un producto: canales, salud, no interrumpir el trabajo, progreso, archivos y avisos.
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

static const char* RAIZ = nullptr;  // certificado raíz de tu servidor (PEM)

SureOTA ota;
bool trabajando = false;   // por ejemplo, un motor encendido
bool sensorBien = true;    // lo que para tu producto signifique «funciona»

void aviso(sureota::Event e, sureota::Error err) {
  using sureota::Event;
  switch (e) {
    case Event::Available: Serial.printf("Hay versión %s: %s\n", ota.package().version.c_str(), ota.package().notes.c_str()); break;
    case Event::NoUpdate: Serial.printf("Nada que instalar (%s)\n", sureota::errorText(err)); break;
    case Event::Installing: Serial.println("Instalando..."); break;
    case Event::Installed: Serial.println("Instalada"); break;
    case Event::Failed: Serial.printf("Falló: %s, HTTP %d\n", sureota::errorText(err), ota.httpStatus()); break;
    case Event::Confirmed: Serial.println("La versión nueva funciona"); break;
    case Event::Reverted: Serial.println("La versión nueva falló: se regresó a la anterior"); break;
  }
}

void setup() {
  Serial.begin(115200);
#if defined(ESP8266)
  LittleFS.begin();  // antes que ota.begin(): ahí se guarda el estado
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin("TU_RED", "TU_CLAVE");
  configTime(0, 0, "pool.ntp.org");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_KEY_MI_PRODUCTO};  // hasta 4: agrega aquí la siguiente para cambiar de llave
  c.manifestUrl = "https://ejemplo.com/ota/manifest.json";
  c.caCert = RAIZ;
  c.headers = {{"Authorization", "Bearer TOKEN_DEL_EQUIPO"}};
  c.channel = "beta";
  c.checkEveryMs = 60UL * 60 * 1000;
  c.allowFilesystem = true;
  c.healthy = [] { return sensorBien && WiFi.status() == WL_CONNECTED; };
  c.canInstall = [] { return !trabajando; };
  c.feed = [] { yield(); };  // si usas watchdog, aliméntalo aquí
  c.onProgress = [](uint32_t hecho, uint32_t total) {
    static int ultimo = -1;
    int p = (int)((uint64_t)hecho * 100 / total);
    if (p / 10 != ultimo) Serial.printf("%d%%\n", p);
    ultimo = p / 10;
  };
  c.onEvent = aviso;
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.printf("OTA: %s\n", sureota::errorText(e));
}

void loop() {
  ota.handle();
}
