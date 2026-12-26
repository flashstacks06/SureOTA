// Lee el manifiesto y el .bin que probar.py dejó en la partición de archivos y los instala con offer()/write().
#include <Arduino.h>
#include <OtaFirme.h>
#include <esp_partition.h>

#include "variante.h"  // VERSION, MODO y la llave; lo escribe probar.py

using namespace otafirme;

OtaFirme ota;

static void instalar() {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  uint32_t largo[2];
  esp_partition_read(p, 0, largo, sizeof largo);
  std::string m(largo[0], '\0');
  esp_partition_read(p, 8, &m[0], m.size());
  Error e = ota.offer(m.data(), m.size());
  Serial.printf("OFERTA %s\n", errorText(e));
  if (e != Error::Ok) return;
  e = ota.beginWrite();
  static uint8_t buf[4096];
  for (uint32_t i = 0; i < largo[1] && e == Error::Ok; i += sizeof buf) {
    uint32_t n = std::min<uint32_t>(sizeof buf, largo[1] - i);
    esp_partition_read(p, 8 + largo[0] + i, buf, n);
    e = ota.write(buf, n);
  }
  if (e == Error::Ok) e = ota.endWrite();
  Serial.printf("INSTALAR %s\n", errorText(e));
  Serial.flush();
}

void setup() {
  Serial.begin(115200);
  OtaFirmeConfig c;
  c.identity = OTAFIRME_ID("qemu", "emulador", VERSION);
  c.keys = {LLAVE};
  if (MODO == 4) c.minSignatures = 2;  // versión nueva mal configurada: begin() falla
  c.trialMs = 3000;
  c.stableMs = 1000;
  c.healthy = [] { return MODO != 3; };
  c.onEvent = [](Event e, Error) {
    if (e == Event::Confirmed) Serial.println("CONFIRMADA");
    if (e == Event::Reverted) Serial.println("REGRESO");
  };
  Error e = ota.begin(c);
  Serial.printf("\nARRANQUE %s prueba=%d inicio=%s\n", VERSION, ota.onTrial(), errorText(e));
  Serial.flush();
  if (MODO == 1) abort();
  if (!strcmp(VERSION, "1.0.0")) {
    ota.handle();
    instalar();
  }
}

void loop() {
  if (MODO == 2) while (true) delay(1000);
  ota.handle();
  delay(50);
}
