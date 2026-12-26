// Para los chips sin Wi-Fi (H2): la red la pondría Ethernet u otro medio.
#include <Arduino.h>
#include <SureOTAPanel.h>

#include "ota_llave.h"

SureOTA ota;
SureOTAPanel panel(ota);  // que también compile sin Wi-Fi

void setup() {
  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_LLAVE_MI_PRODUCTO};
  c.manifestUrl = "https://ejemplo.com/ota/manifest.json";
  ota.begin(c);
  SureOTAPanelConfig p;
  p.url = "https://ejemplo.com";
  p.code = "x";
  panel.begin(p);
}

void loop() {
  ota.handle();
  panel.handle();
}
