// Para los chips sin Wi-Fi (H2): la red la pondría Ethernet u otro medio.
#include <Arduino.h>
#include <OtaFirme.h>

#include "ota_llave.h"

OtaFirme ota;

void setup() {
  OtaFirmeConfig c;
  c.identity = OTAFIRME_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_LLAVE_MI_PRODUCTO};
  c.manifestUrl = "https://ejemplo.com/ota/manifest.json";
  ota.begin(c);
}

void loop() { ota.handle(); }
