# Guía paso a paso

De cero a tu primera actualización, en tu red local y sin servidor. Necesitas un ESP32 o ESP8266, su cable USB, PlatformIO, Python 3.8+ y `openssl`.

> **¿Empiezas de cero?** `sureota.py new mi-producto` hace los pasos 1 a 3 por ti: mira el [inicio rápido](../README.es.md#inicio-rápido). Esta guía es para agregar SureOTA a tu propio proyecto y entender cada parte.

## 1. Descarga la librería

```bash
git clone https://github.com/flashstacks06/SureOTA.git
```

En tu proyecto, `platformio.ini`:

```ini
[env:mi_placa]
platform = espressif32
board = esp32dev
framework = arduino
lib_deps = symlink:///ruta/a/SureOTA
```

En ESP8266 usa `platform = espressif8266` y tu placa. En Arduino IDE, copia la carpeta a `Arduino/libraries` e instala **ArduinoJson 7** desde el gestor de librerías.

## 2. Crea tu llave

```bash
python3 /ruta/a/SureOTA/tools/sureota.py create-key mi-producto --out src/ota_key.h
```

Te pide una contraseña tres veces: dos para elegirla y una para sacar la parte pública.

| Archivo | Qué es | ¿Va al repositorio? |
|---|---|---|
| `~/.sureota/mi-producto.pem` | Llave **privada** | **Nunca.** Guarda una copia fuera de la computadora |
| `~/.sureota/mi-producto.pub.pem` | Llave pública | Puede ir |
| `src/ota_key.h` | La pública, lista para C++ | Sí |

## 3. Graba la versión 1.0.0 por cable

Busca la dirección de tu computadora en la red (por ejemplo `192.168.1.50`) y parte de este `src/main.cpp`:

```cpp
#include <Arduino.h>
#include <SureOTA.h>
#include <WiFi.h>  // en ESP8266: <ESP8266WiFi.h>
#include "ota_key.h"

SureOTA ota;

void setup() {
  Serial.begin(115200);
  WiFi.begin("TU_RED", "TU_CLAVE");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_KEY_MI_PRODUCTO};
  c.manifestUrl = "http://192.168.1.50:8000/manifest.json";
  c.allowInsecure = true;  // SOLO para esta prueba en tu red
  c.checkEveryMs = 60000;
  c.onEvent = [](sureota::Event e, sureota::Error err) {
    Serial.printf("%s: evento %d, %s\n", ota.version().c_str(), (int)e, sureota::errorText(err));
  };
  sureota::Error e = ota.begin(c);
  Serial.printf("Versión %s, inicio: %s\n", ota.version().c_str(), sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
}
```

`identity` lleva tres datos: el **producto**, la **placa** (cámbiala si cambias de pines o de chip) y la **versión**, siempre con tres números.

```bash
pio run -t upload && pio device monitor
```

## 4. Firma la 1.1.0

Cambia `"1.0.0"` por `"1.1.0"`, compila **sin grabar** y firma:

```bash
pio run
python3 /ruta/a/SureOTA/tools/sureota.py sign .pio/build/mi_placa/firmware.bin --key mi-producto
```

![Salida de la herramienta al firmar, verificar y cambiar el porcentaje](img/terminal.png)

## 5. Mira cómo se actualiza

```bash
python3 /ruta/a/SureOTA/tools/sureota.py serve --lan
```

En menos de un minuto o dos, el monitor debe mostrar los eventos `Available` (0), `Installing` (2) e `Installed` (3), un reinicio con «Versión 1.1.0» y, unos 45 segundos después, `Confirmed` (5).

## 6. Provoca una falla (ESP32)

Vale la pena verlo antes de confiar en él. Pon la versión `1.2.0` con `abort();` al final de `setup()`, compila y firma. El equipo la instala, falla, regresa a la 1.1.0 y avisa `Reverted` (6). Al tercer intento la bloquea.

Para seguir, publica el arreglo como `1.2.1`.

## 7. Pasa a producción

1. Sube la carpeta `publish/` a un servidor con HTTPS: [Publicar](PUBLICAR.md).
2. Pon esa dirección en `manifestUrl`, el certificado raíz en `caCert` y **quita `allowInsecure`**.
3. Regresa `checkEveryMs` a algo razonable (el predeterminado es 6 horas).
4. Completa las [pruebas en placa](PRUEBAS_EN_PLACA.md).
