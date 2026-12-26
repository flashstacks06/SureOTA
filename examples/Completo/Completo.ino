// Las opciones que suele necesitar un producto: canales, salud, no interrumpir el trabajo, progreso, archivos y avisos.
#include <OtaFirme.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#else
#include <WiFi.h>
#endif
#include "ota_llave.h"

static const char* RAIZ = nullptr;  // certificado raíz de tu servidor (PEM)

OtaFirme ota;
bool trabajando = false;   // por ejemplo, un motor encendido
bool sensorBien = true;    // lo que para tu producto signifique «funciona»

void aviso(otafirme::Event e, otafirme::Error err) {
  using otafirme::Event;
  switch (e) {
    case Event::Available: Serial.printf("Hay versión %s: %s\n", ota.package().version.c_str(), ota.package().notes.c_str()); break;
    case Event::NoUpdate: Serial.printf("Nada que instalar (%s)\n", otafirme::errorText(err)); break;
    case Event::Installing: Serial.println("Instalando..."); break;
    case Event::Installed: Serial.println("Instalada"); break;
    case Event::Failed: Serial.printf("Falló: %s, HTTP %d\n", otafirme::errorText(err), ota.httpStatus()); break;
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

  OtaFirmeConfig c;
  c.identity = OTAFIRME_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_LLAVE_MI_PRODUCTO};  // hasta 4: agrega aquí la siguiente para cambiar de llave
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
  otafirme::Error e = ota.begin(c);
  if (e != otafirme::Error::Ok) Serial.printf("OTA: %s\n", otafirme::errorText(e));
}

void loop() {
  ota.handle();
}
