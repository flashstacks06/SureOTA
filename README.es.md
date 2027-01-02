[English](README.md) · **Español**

![SureOTA: actualizaciones por internet firmadas para ESP32 y ESP8266](docs/img/portada.svg)

[![pruebas](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml/badge.svg)](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml) [![Licencia MIT](https://img.shields.io/badge/licencia-MIT-blue)](LICENSE)

Librería de Arduino para actualizar equipos por internet sin miedo a dejarlos inservibles. De forma predeterminada el equipo solo instala lo que **tú firmaste** y, si es un ESP32 y la versión nueva falla, **regresa solo a la anterior**.

▶ **[Mira el video](docs/video/SureOTA-es.mp4)** (79 segundos).

> **Versión inicial, sin probar en placas reales.** El motor tiene pruebas automáticas, el regreso automático se probó en el emulador de Espressif (ESP32) y los ejemplos compilan. Antes de usarla en equipos que no puedas alcanzar con un cable, completa la [lista de pruebas en placa](docs/PRUEBAS_EN_PLACA.md).

## Inicio rápido

![Tres pasos: crear el proyecto, cargarlo por cable una vez y mandar actualizaciones por Wi-Fi](docs/img/pasos.svg)

Necesitas [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html), Python 3.8+, `openssl` y un ESP32 o ESP8266 con su cable USB. No hace falta servidor: para esta prueba tu computadora es el servidor.

**1. Crea el proyecto.** Te pide una contraseña para la llave y tu Wi-Fi (de 2.4 GHz).

```bash
git clone https://github.com/flashstacks06/SureOTA.git
python3 SureOTA/tools/sureota.py new mi-producto         # otras placas: --board esp32-s3-devkitc-1, d1_mini…
```

**2. Cárgalo por cable**, solo esta vez. Deja el monitor abierto.

```bash
cd mi-producto
pio run -t upload -t monitor
```

En el monitor deberías ver `Version 1.0.0, start: …`.

**3. Manda una actualización.** Cambia `"1.0.0"` por `"1.1.0"` en `src/main.cpp` y, en otra terminal, dentro de `mi-producto`:

```bash
python3 ../SureOTA/tools/sureota.py send
```

`send` te pide la contraseña de la llave. Déjalo corriendo, con la placa en la misma red que tu computadora. El proyecto de prueba busca versiones cada 30 segundos y el monitor muestra, en orden (los mensajes salen en inglés):

```text
OTA: new version available (…)
OTA: installing (…)
OTA: installed, restarting (…)
Version 1.1.0, start: …
```

En ESP32, después aparece `OTA: confirmed: the new version works`, cuando pasa la prueba.

> **Guarda una copia de tu llave privada** (`~/.sureota`) fuera de la computadora. Sin ella no podrás volver a actualizar tus equipos por internet.

Eso es una prueba en tu propia red. Para equipos reales, [publica con HTTPS](docs/PUBLICAR.md).

### ¿Cuál es tu caso?

| Quiero… | Ve aquí |
|---|---|
| Usar **Arduino IDE** | [Guía de Arduino IDE](docs/ARDUINO_IDE.md) |
| Agregarlo a **un proyecto que ya tengo** | [Guía paso a paso](docs/GUIA.md) |
| Solo **subir un `.bin` desde el navegador** | [Ejemplo `LocalPortal`](examples/LocalPortal/LocalPortal.ino) (viene sin firma; ponle contraseña) |
| Empezar **sin llaves de firma** | `new mi-producto --unsigned` — así quien controle el servidor o tu red puede instalar lo que quiera ([detalles](docs/SEGURIDAD.md#sin-firma)) |

## Así se ve en tu código

Lo esencial, para un ESP32. `ota_key.h` es el archivo con tu llave pública que `new` o `create-key` escriben por ti.

```cpp
#include <SureOTA.h>
#include <WiFi.h>
#include "ota_key.h"

SureOTA ota;

// pega el certificado raíz de tu servidor (PEM)
const char* ROOT_CA = "-----BEGIN CERTIFICATE-----\n...";

void setup() {
  Serial.begin(115200);
  WiFi.begin("TU_RED", "TU_CONTRASEÑA");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("mi-producto", "placa-v1", "1.0.0");  // qué es este equipo
  c.keys = {OTA_KEY_MI_PRODUCTO};                               // de quién acepta actualizaciones
  c.manifestUrl = "https://example.com/ota/manifest.json";      // dónde las busca
  c.caCert = ROOT_CA;                                           // para comprobar que el servidor es el tuyo
  c.onEvent = [](sureota::Event e, sureota::Error err) { Serial.printf("OTA: event %d, %s\n", (int)e, sureota::errorText(err)); };
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.println(sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();   // hace todo lo demás
  // tu código
}
```

Versión completa, con mensajes de error y otros chips: [`Minimal`](examples/Minimal/Minimal.ino).

## Cómo funciona

![Tú firmas en tu computadora, el servidor solo guarda archivos y el equipo comprueba la firma antes de instalar](docs/img/flujo.svg)

La versión nueva entra **a prueba** (ESP32). Si no demuestra que funciona, el equipo vuelve a la anterior:

![La versión nueva se confirma si funciona 30 segundos seguidos; si falla, regresa a la anterior y a la tercera falla se bloquea](docs/img/prueba.svg)

### Actualizar desde el navegador

<img src="docs/img/portal-instalada.png" width="420" alt="Página de actualización del equipo: se eligen manifest.json y el .bin, y se pulsa Instalar">

Sin necesidad de servidor: abres `http://IP_DEL_EQUIPO/update`, eliges el `.bin` y pulsas Instalar. Si el equipo exige firma (como en la captura), la página pide además `manifest.json`. Ver el [ejemplo `LocalPortal`](examples/LocalPortal/LocalPortal.ino).

## Qué incluye

- **Firma activada de fábrica** (ECDSA P-256), comprobada *antes* de borrar la flash. Se puede desactivar a propósito.
- **Regreso automático** en ESP32, y bloqueo de una versión que falla 3 veces.
- **Despliegue por porcentaje:** 10 % hoy, 100 % mañana, sin volver a firmar.
- **Canales** (`stable`, `beta`…), varios productos y placas en un mismo manifiesto.
- **Descargas que se reanudan** tras un corte.
- **Cambio de llave** sin perder equipos, y opción de exigir varias firmas.
- **Actualizar desde el navegador:** `SureOTAPortal` pone una página `/update` en el equipo en tres líneas, con tu título y color. También hay versión para ESPAsyncWebServer (ESP32).
- **Cualquier medio:** HTTP(S) incluido; con unas líneas, también SD, MQTT o BLE.
- **No interrumpe:** tú decides cuándo se puede instalar y reiniciar.
- **Sin servidor especial:** se publica una carpeta de archivos.
- **Panel opcional:** [SureOTA Pro](#librería-gratis-y-panel-de-pago) muestra todas tus placas y su versión (de pago, próximamente).

## Librería gratis y panel de pago

La librería es gratis y está completa: firma, actualiza y regresa a la versión anterior sin el panel. **[SureOTA Pro](https://flashstacks06.github.io/SureOTA/)** es un panel de pago para cuando tienes muchas placas y quieres ver qué está pasando.

[![SureOTA Pro: lista de placas con su estado, versión y último suceso](docs/img/panel.png)](https://flashstacks06.github.io/SureOTA/)

*Placas simuladas.*

| | SureOTA (esta librería) | SureOTA Pro |
|---|---|---|
| Firma, regreso en ESP32, porcentajes y canales | Sí | Sí, usa la librería |
| Publicar | Archivos y terminal | También desde el navegador |
| Qué versión tiene cada placa y cuáles están en línea | No | Sí |
| Fallas e historial de cada placa | No | Sí |
| Cambiar el porcentaje, frenar o retirar una versión | Terminal | Un botón |
| Usuarios con contraseña | No | Sí: administrador o solo ver |
| Dónde corre | Cualquier servidor de archivos | Tu propio servidor, con Node.js 24 |
| Precio | Gratis, MIT | 149 USD, un solo pago, placas ilimitadas |

**El panel todavía no está a la venta.** [Mira qué hace y prueba la simulación](https://flashstacks06.github.io/SureOTA/) (página en inglés).

## Compatibilidad

| Placa | Actualizaciones firmadas | Regresa sola si falla |
|---|---|---|
| Familia ESP32 | ✅ | ✅ |
| ESP8266 | ✅ | ❌ |
| Raspberry Pi Pico W / Pico 2 W | ✅ | ❌ |

**Aún sin probar en placas reales;** el regreso automático solo se probó en el emulador de ESP32. En ESP8266 y Pico, una versión que no arranque solo se arregla por cable.

En todos los ESP32 hace falta una tabla de particiones con **dos** espacios de app (`ota_0` y `ota_1`). La mayoría de las predeterminadas los tiene; `huge_app` no.

<details>
<summary><b>Resultados de compilación chip por chip</b></summary>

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
| Raspberry Pi Pico W y Pico 2 W (núcleo [arduino-pico](https://github.com/earlephilhower/arduino-pico)) | Compila, sin regreso automático | | |

El PlatformIO oficial solo trae Arduino 2. Para los chips nuevos usa [pioarduino](https://github.com/pioarduino/platform-espressif32) o Arduino IDE.

</details>

![El ESP32 conserva la versión anterior en otra partición; el ESP8266 la reemplaza al reiniciar](docs/img/copias.svg)

<details>
<summary><b>ESP8266 y Pico W / Pico 2 W: límites y configuración</b></summary>

**El ESP8266 no puede regresar solo.** Al reiniciar, copia la versión nueva encima de la anterior, así que no queda respaldo. La firma, la huella, el porcentaje y los canales funcionan igual, pero una versión firmada que no arranque solo se arregla por cable. Prueba más tiempo con pocos equipos. Además:

- Necesita la hora (`configTime`) para comprobar el certificado del servidor.
- Guarda su estado en LittleFS: llama a `LittleFS.begin()` antes que a `ota.begin()`. SureOTA nunca lo formatea.
- Con HTTPS usa alrededor de 30 KB de memoria libre durante la descarga (estimado, no medido).
- El firmware nuevo debe caber en el espacio libre junto al actual.

**Las Pico W y Pico 2 W** tampoco pueden regresar: lo dicho del ESP8266 sobre el respaldo, la hora y LittleFS vale también para ellas. Además:

- Crea el proyecto con `new mi-producto --board rpipicow` (o `rpipico2w`): reserva el espacio de LittleFS donde la versión nueva espera el reinicio. No cambies ese tamaño entre versiones.
- En un proyecto propio de PlatformIO agrega `lib_ignore = iLabs Hearth`.
- No aceptan imágenes de archivos: borrarían ese espacio y el estado de SureOTA.

</details>

## Documentación

| | |
|---|---|
| [Guía paso a paso](docs/GUIA.md) | De cero a tu primera actualización |
| [Arduino IDE](docs/ARDUINO_IDE.md) | Instalar la librería, exportar el `.bin` y mandar tu primera actualización |
| [Publicar](docs/PUBLICAR.md) | Dónde subir los archivos, porcentajes, canales, retirar una versión |
| [Prueba y regreso](docs/REGRESO.md) | Cómo decide si la versión nueva funciona |
| [Recetas](docs/RECETAS.md) | SD, MQTT, BLE, portal local, cambio de llave, archivos, watchdog |
| [Referencia](docs/REFERENCIA.md) | Opciones, métodos, eventos y errores |
| [Problemas comunes](docs/PROBLEMAS.md) | Qué hacer con cada error |
| [Seguridad](docs/SEGURIDAD.md) | Contra qué protege y contra qué no |
| [Formato del manifiesto](docs/FORMATO.md) | Para hacer tus propias herramientas |
| [Pruebas en placa](docs/PRUEBAS_EN_PLACA.md) | Lista antes de vender equipos |
| [Contribuir](CONTRIBUTING.md) | Correr las pruebas y agregar plataformas |

Ejemplos: [`Minimal`](examples/Minimal/Minimal.ino), [`Full`](examples/Full/Full.ino), [`LocalPortal`](examples/LocalPortal/LocalPortal.ino) (actualizar desde el navegador), [`AsyncPortal`](examples/AsyncPortal/AsyncPortal.ino) (lo mismo con ESPAsyncWebServer), [`NoSignature`](examples/NoSignature/NoSignature.ino) (sin llaves), [`ButtonInstall`](examples/ButtonInstall/ButtonInstall.ino) (instalar con botón), [`HealthCheck`](examples/HealthCheck/HealthCheck.ino) (tu propia comprobación), [`FromSDCard`](examples/FromSDCard/FromSDCard.ino) (desde tarjeta SD) y [`WithPanel`](examples/WithPanel/WithPanel.ino).

## Otras opciones que conviene conocer

<details>
<summary><b>Comparación con otras librerías</b></summary>

Revisado en diciembre de 2026, según su propia documentación:

| | SureOTA | [esp32FOTA](https://github.com/chrisjoyce911/esp32FOTA) | [ESP32-OTA-Pull](https://github.com/mikalhart/ESP32-OTA-Pull) | [ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) (gratuita) |
|---|---|---|---|---|
| Firma del firmware | De fábrica | Opcional | No la menciona | No (MD5) |
| Regreso automático administrado | Sí (ESP32) | No lo menciona | No lo menciona | No lo menciona |
| Porcentaje de equipos | Sí | No lo menciona | No; por MAC | No |
| Imagen de archivos | Sí | Sí | No la menciona | Sí |
| Firmware comprimido | No | Sí | No lo menciona | No lo menciona |
| Página web lista | Sí | Sí | No | Sí |
| RP2040 / RP2350 | Sí, con Wi-Fi (nuevo) | No | No | Sí |
| Tiempo en uso | Nueva | Años | Años | Años |

Si solo quieres una página para subir un `.bin` en tu mesa, sirven las dos; ElegantOTA tiene años de uso.

</details>

**Lo que SureOTA no hace:** actualizaciones diferenciales, firmware comprimido, cifrado del `.bin`, ni transportes MQTT/BLE ya hechos. Para ver el estado de todos los equipos está [SureOTA Pro](#librería-gratis-y-panel-de-pago).

## Licencia

[MIT](LICENSE)
