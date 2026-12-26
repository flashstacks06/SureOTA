[English](README.md) · **Español**

![SureOTA: actualizaciones por internet firmadas para ESP32 y ESP8266](docs/img/portada.svg)

[![pruebas](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml/badge.svg)](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml) [![Licencia MIT](https://img.shields.io/badge/licencia-MIT-blue)](LICENSE)

Librería de Arduino para actualizar equipos por internet sin miedo a dejarlos inservibles. El equipo solo instala lo que **tú firmaste** y, si es un ESP32 y la versión nueva falla, **regresa solo a la anterior**.

> **Versión 0.1.0, sin probar en placas reales.** El motor tiene pruebas automáticas, el regreso automático se probó en el emulador de Espressif (ESP32) y los ejemplos compilan. Antes de usarla en equipos que no puedas alcanzar con un cable, completa la [lista de pruebas en placa](docs/PRUEBAS_EN_PLACA.md).

## Cómo funciona

![Tú firmas en tu computadora, el servidor solo guarda archivos y el equipo comprueba la firma antes de instalar](docs/img/flujo.svg)

La versión nueva entra **a prueba** (ESP32). Si no demuestra que funciona, el equipo vuelve a la anterior:

![La versión nueva se confirma si funciona 30 segundos seguidos; si falla, regresa a la anterior y a la tercera falla se bloquea](docs/img/prueba.svg)

## Qué incluye

- **Firma obligatoria** (ECDSA P-256), comprobada *antes* de borrar la flash.
- **Regreso automático** en ESP32, y bloqueo de una versión que falla 3 veces.
- **Despliegue por porcentaje:** 10 % hoy, 100 % mañana, sin volver a firmar.
- **Canales** (`estable`, `beta`…), varios productos y placas en un mismo manifiesto.
- **Descargas que se reanudan** tras un corte.
- **Cambio de llave** sin perder equipos, y opción de exigir varias firmas.
- **Cualquier medio:** HTTP(S) incluido; con unas líneas, también SD, MQTT o BLE.
- **No interrumpe:** tú decides cuándo se puede instalar y reiniciar.
- **Sin servidor especial:** se publica una carpeta de archivos.

## Empezar

Necesitas Python 3.8+ y `openssl`. La [guía paso a paso](docs/GUIA.md) lleva de cero a tu primera actualización.

```ini
; platformio.ini
lib_deps = https://github.com/flashstacks06/SureOTA.git#v0.1.0
```

```bash
python3 tools/sureota.py crear-llave mi-producto --salida src/ota_llave.h
```

```cpp
#include <SureOTA.h>
#include "ota_llave.h"

SureOTA ota;

void setup() {
  // ... conecta el Wi-Fi ...
  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_LLAVE_MI_PRODUCTO};
  c.manifestUrl = "https://ejemplo.com/ota/manifest.json";
  c.caCert = CERTIFICADO_RAIZ;
  ota.begin(c);
}

void loop() { ota.handle(); }
```

Para publicar la siguiente versión, sube el número, compila y firma:

![Salida de la herramienta: firma la versión 1.1.0 para el 10 % de los equipos, la verifica y sube el porcentaje a 100](docs/img/terminal.png)

> **Guarda una copia de tu llave privada** (`~/.sureota`) fuera de la computadora. Sin ella no podrás volver a actualizar tus equipos por internet.

## Compatibilidad

«Compila» quiere decir que los ejemplos se compilaron para ese chip, no que se probaran en una placa.

| Chip | Arduino 2.0.17 | Arduino 3.3.13 | Arduino 4.0.0 |
|---|---|---|---|
| ESP32 | Compila y pasa en el emulador | Compila | Compila |
| ESP32-S2, S3, C3 | Compila | Compila | Compila |
| ESP32-C5, C6, P4 | No existe | Compila | Compila |
| ESP32-H2 (sin Wi-Fi: requiere otra red) | No existe | Compila | Compila |
| ESP32-S31 | No existe | No existe | Compila |
| ESP32-C2, C61 | No existe | Sin compilar | Sin compilar |
| ESP8266 (núcleo 3.1.2) | Compila, sin regreso automático | | |

El PlatformIO oficial solo trae Arduino 2. Para los chips nuevos usa [pioarduino](https://github.com/pioarduino/platform-espressif32) o Arduino IDE.

![El ESP32 conserva la versión anterior en otra partición; el ESP8266 la reemplaza al reiniciar](docs/img/copias.svg)

**El ESP8266 no puede regresar solo.** Al reiniciar, copia la versión nueva encima de la anterior, así que no queda respaldo. La firma, la huella, el porcentaje y los canales funcionan igual, pero una versión firmada que no arranque solo se arregla por cable. Prueba más tiempo con pocos equipos. Además:

- Necesita la hora (`configTime`) para comprobar el certificado del servidor.
- Guarda su estado en LittleFS: llama a `LittleFS.begin()` antes que a `ota.begin()`. SureOTA nunca lo formatea.
- Con HTTPS usa alrededor de 30 KB de memoria libre durante la descarga (estimado, no medido).
- El firmware nuevo debe caber en el espacio libre junto al actual.

En todos los ESP32 hace falta una tabla de particiones con **dos** espacios de app (`ota_0` y `ota_1`). La mayoría de las predeterminadas los tiene; `huge_app` no.

## Documentación

| | |
|---|---|
| [Guía paso a paso](docs/GUIA.md) | De cero a tu primera actualización |
| [Publicar](docs/PUBLICAR.md) | Dónde subir los archivos, porcentajes, canales, retirar una versión |
| [Prueba y regreso](docs/REGRESO.md) | Cómo decide si la versión nueva funciona |
| [Recetas](docs/RECETAS.md) | SD, MQTT, BLE, portal local, cambio de llave, archivos, watchdog |
| [Referencia](docs/REFERENCIA.md) | Opciones, métodos, eventos y errores |
| [Problemas comunes](docs/PROBLEMAS.md) | Qué hacer con cada error |
| [Seguridad](docs/SEGURIDAD.md) | Contra qué protege y contra qué no |
| [Formato del manifiesto](docs/FORMATO.md) | Para hacer tus propias herramientas |
| [Pruebas en placa](docs/PRUEBAS_EN_PLACA.md) | Lista antes de vender equipos |
| [Contribuir](CONTRIBUTING.md) | Correr las pruebas y agregar plataformas |

Ejemplos: [`Minimo`](examples/Minimo/Minimo.ino), [`Completo`](examples/Completo/Completo.ino), [`PortalLocal`](examples/PortalLocal/PortalLocal.ino) y [`ConPanel`](examples/ConPanel/ConPanel.ino).

## Otras opciones que conviene conocer

Revisado en diciembre de 2026, según su propia documentación:

| | SureOTA | [esp32FOTA](https://github.com/chrisjoyce911/esp32FOTA) | [ESP32-OTA-Pull](https://github.com/mikalhart/ESP32-OTA-Pull) | [ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) (gratuita) |
|---|---|---|---|---|
| Firma del firmware | Obligatoria | Opcional | No la menciona | No (MD5) |
| Regreso automático administrado | Sí (ESP32) | No lo menciona | No lo menciona | No lo menciona |
| Porcentaje de equipos | Sí | No lo menciona | No; por MAC | No |
| Imagen de archivos | Sí | Sí | No la menciona | Sí |
| Firmware comprimido | No | Sí | No lo menciona | No lo menciona |
| Página web lista | Ejemplo sencillo | Sí | No | Sí, más completa |
| RP2040 / RP2350 | No | No | No | Sí |
| Tiempo en uso | Nueva | Años | Años | Años |

Si solo quieres una página para subir un `.bin` en tu mesa, ElegantOTA es mejor opción.

**Lo que SureOTA no hace:** actualizaciones diferenciales, firmware comprimido, cifrado del `.bin`, ni transportes MQTT/BLE ya hechos. El panel con el estado de todos los equipos es un proyecto aparte: SureOTA-Panel.

## Licencia

[MIT](LICENSE)
