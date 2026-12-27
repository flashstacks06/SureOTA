[English](README.md) · **Español**

![SureOTA: actualizaciones por internet firmadas para ESP32 y ESP8266](docs/img/portada.svg)

[![pruebas](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml/badge.svg)](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml) [![Licencia MIT](https://img.shields.io/badge/licencia-MIT-blue)](LICENSE)

Librería de Arduino para actualizar equipos por internet sin miedo a dejarlos inservibles. De forma predeterminada el equipo solo instala lo que **tú firmaste** y, si es un ESP32 y la versión nueva falla, **regresa solo a la anterior**.

▶ **[Mira el video](docs/video/SureOTA-es.mp4)** (79 segundos).

> **Versión inicial, sin probar en placas reales.** El motor tiene pruebas automáticas, el regreso automático se probó en el emulador de Espressif (ESP32) y los ejemplos compilan. Antes de usarla en equipos que no puedas alcanzar con un cable, completa la [lista de pruebas en placa](docs/PRUEBAS_EN_PLACA.md).

## Inicio rápido

Con Arduino IDE, sigue [esta guía](docs/ARDUINO_IDE.md). Con [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html) necesitas Python 3.8+ y `openssl`.

```bash
git clone https://github.com/flashstacks06/SureOTA.git
python3 SureOTA/tools/sureota.py new mi-producto         # otras placas: --board esp32-s3-devkitc-1, d1_mini…
cd mi-producto
pio run -t upload -t monitor                             # por cable, solo esta vez
```

`new` crea tu llave de firma y un proyecto completo con tu Wi-Fi. Para mandar la primera actualización, cambia `"1.0.0"` por `"1.1.0"` en `src/main.cpp` y, en otra terminal:

```bash
python3 ../SureOTA/tools/sureota.py send   # compila, firma, publica y sirve: la placa se actualiza sola
```

**¿Sin firmar?** Para empezar sin llaves ni contraseña, usa `new mi-producto --unsigned`; el resto es igual. Ojo: así quien controle el servidor o la red puede instalar lo que quiera en tu placa. Ver [Seguridad](docs/SEGURIDAD.md#sin-firma).

Eso es una prueba en tu propia red. Para equipos reales, [publica con HTTPS](docs/PUBLICAR.md). Para agregar SureOTA a un proyecto que ya tienes, sigue la [guía paso a paso](docs/GUIA.md).

> **Guarda una copia de tu llave privada** (`~/.sureota`) fuera de la computadora. Sin ella no podrás volver a actualizar tus equipos por internet.

## Cómo funciona

![Tú firmas en tu computadora, el servidor solo guarda archivos y el equipo comprueba la firma antes de instalar](docs/img/flujo.svg)

La versión nueva entra **a prueba** (ESP32). Si no demuestra que funciona, el equipo vuelve a la anterior:

![La versión nueva se confirma si funciona 30 segundos seguidos; si falla, regresa a la anterior y a la tercera falla se bloquea](docs/img/prueba.svg)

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

![El ESP32 conserva la versión anterior en otra partición; el ESP8266 la reemplaza al reiniciar](docs/img/copias.svg)

**El ESP8266 no puede regresar solo.** Al reiniciar, copia la versión nueva encima de la anterior, así que no queda respaldo. La firma, la huella, el porcentaje y los canales funcionan igual, pero una versión firmada que no arranque solo se arregla por cable. Prueba más tiempo con pocos equipos. Además:

- Necesita la hora (`configTime`) para comprobar el certificado del servidor.
- Guarda su estado en LittleFS: llama a `LittleFS.begin()` antes que a `ota.begin()`. SureOTA nunca lo formatea.
- Con HTTPS usa alrededor de 30 KB de memoria libre durante la descarga (estimado, no medido).
- El firmware nuevo debe caber en el espacio libre junto al actual.

**Las Pico W y Pico 2 W** tampoco pueden regresar: lo dicho del ESP8266 sobre el respaldo, la hora y LittleFS vale también para ellas. Además:

- Crea el proyecto con `new mi-producto --board rpipicow` (o `rpipico2w`): reserva el espacio de LittleFS donde la versión nueva espera el reinicio. No cambies ese tamaño entre versiones.
- En un proyecto propio de PlatformIO agrega `lib_ignore = iLabs Hearth`.
- No aceptan imágenes de archivos: borrarían ese espacio y el estado de SureOTA.

En todos los ESP32 hace falta una tabla de particiones con **dos** espacios de app (`ota_0` y `ota_1`). La mayoría de las predeterminadas los tiene; `huge_app` no.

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

**Lo que SureOTA no hace:** actualizaciones diferenciales, firmware comprimido, cifrado del `.bin`, ni transportes MQTT/BLE ya hechos. Para ver el estado de todos los equipos está [SureOTA Pro](#librería-gratis-y-panel-de-pago).

## Licencia

[MIT](LICENSE)
