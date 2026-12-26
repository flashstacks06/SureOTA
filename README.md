# OtaFirme

Actualizaciones por internet (OTA) firmadas para **ESP32 y ESP8266** con Arduino. El equipo solo instala lo que tú firmaste y, si es un ESP32 y la versión nueva falla, regresa solo a la anterior.

> **Estado: 0.1.0, sin probar en placas reales.** El motor tiene pruebas automáticas, el regreso automático se probó en el emulador de Espressif (ESP32) y los ejemplos compilan (ver [Compatibilidad](#compatibilidad)). Antes de usarla en equipos que no puedas alcanzar con un cable, completa la [lista de pruebas en placa](docs/PRUEBAS_EN_PLACA.md).

## Qué hace

- **Firma obligatoria** (ECDSA P-256), comprobada *antes* de borrar la flash. Cubre producto, hardware, canal, versión, tamaño y huella.
- **Periodo de prueba** (ESP32): la versión nueva debe demostrar que funciona. Si no lo logra, se traba o se reinicia, el equipo vuelve a la anterior.
- **Sin reinstalación sin fin:** una versión que falla 3 veces en un equipo queda bloqueada en él, junto con las anteriores. Publica el arreglo con un número mayor.
- **No acepta versiones anteriores**, salvo que lo permitas.
- **Despliegue por porcentaje:** 5 % hoy, 100 % mañana, sin volver a firmar.
- **Canales** (`estable`, `beta`…), varios productos y placas en un mismo manifiesto, y versiones intermedias obligatorias.
- **Cambio de llave** sin perder equipos, y opción de exigir varias firmas.
- **Descargas que se reanudan** tras un corte, con reintentos cada vez más espaciados.
- **Cualquier medio:** HTTP(S) incluido; MQTT, BLE, SD o una página local con `offer()` y `write()`.
- **No interrumpe:** `canInstall` decide cuándo se puede instalar y reiniciar.
- **Sin servidor especial:** se publica una carpeta de archivos estáticos.

## Empezar

Necesitas Python 3.8+ y `openssl` en tu computadora.

**1. Instalar.** En PlatformIO:

```ini
lib_deps = symlink:///ruta/a/OtaFirme
```

En Arduino IDE, copia la carpeta a `Arduino/libraries` e instala también ArduinoJson 7.

**2. Crear tu llave** (una por producto):

```bash
python3 tools/otafirme.py crear-llave mi-producto --salida src/ota_llave.h
```

La privada queda en `~/.otafirme`, cifrada con tu contraseña. **Guarda una copia fuera de la computadora:** sin ella no podrás volver a actualizar tus equipos. Nunca la subas al repositorio ni al servidor.

**3. Usarla en el firmware:**

```cpp
#include <OtaFirme.h>
#include "ota_llave.h"

OtaFirme ota;

void setup() {
  // ... conecta el Wi-Fi ...
  OtaFirmeConfig c;
  c.identity = OTAFIRME_ID("mi-producto", "placa-v1", "1.0.0");
  c.keys = {OTA_LLAVE_MI_PRODUCTO};
  c.manifestUrl = "https://ejemplo.com/ota/manifest.json";
  c.caCert = CERTIFICADO_RAIZ;
  ota.begin(c);
}

void loop() { ota.handle(); }
```

**4. Publicar una versión.** Sube el número en `OTAFIRME_ID`, compila y firma:

```bash
python3 tools/otafirme.py firmar firmware.bin --llave mi-producto --porcentaje 10
```

La herramienta lee producto, placa y versión del propio `.bin`. Sube la carpeta `publicar/`: primero los `.bin` y al final `manifest.json`. Cuando veas que va bien:

```bash
python3 tools/otafirme.py porcentaje 1.1.0 100
```

Para probar en tu red sin servidor: `otafirme.py servir --red`, con `c.allowInsecure = true` solo durante la prueba.

Más en [`examples/`](examples): `Minimo`, `Completo` y `PortalLocal`.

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

**El ESP8266 no puede regresar solo.** Al reiniciar, copia la versión nueva encima de la anterior, así que no queda respaldo. La firma, la huella, el porcentaje y los canales funcionan igual, pero una versión firmada que no arranque solo se arregla por cable. Prueba más tiempo con pocos equipos. Además:

- Necesita la hora (`configTime`) para comprobar el certificado del servidor.
- Guarda su estado en LittleFS: llama a `LittleFS.begin()` antes que a `ota.begin()`. OtaFirme nunca lo formatea.
- Con HTTPS usa alrededor de 30 KB de memoria libre durante la descarga (estimado, no medido).
- El firmware nuevo debe caber en el espacio libre junto al actual.

En todos los ESP32 hace falta una tabla de particiones con **dos** espacios de app (`ota_0` y `ota_1`). La mayoría de las predeterminadas los tiene; `huge_app` no.

## Cómo decide si la versión nueva funciona (ESP32)

Queda confirmada cuando, durante `stableMs` seguidos (30 s):

1. pudo descargar el manifiesto y encontrar en él una firma válida para este equipo, es decir, **todavía puede recibir otra actualización**; y
2. `healthy()` devuelve `true`, si la definiste. Pon ahí lo que para tu producto signifique «funciona».

Si no lo logra en `trialMs` (10 min), se regresa. También se regresa con **cualquier reinicio antes de confirmarse**, incluido un corte de luz; en ese caso lo vuelve a intentar, hasta `maxAttempts`.

- Si tu servidor está caído justo después de actualizar, los equipos se regresarán. Sube `trialMs` si te puede pasar.
- Sin `manifestUrl` ni `healthy`, o con `manualConfirm`, tienes que llamar a `confirm()`.
- Si `loop()` se traba, un reloj aparte reinicia al doble de `trialMs`. Ese último recurso no espera a `canInstall`.
- Mientras está a prueba no acepta otra actualización: pisaría el respaldo.

## Opciones

| Opción | Predeterminado | Para qué |
|---|---|---|
| `identity`, `keys` | — | Obligatorias. Hasta 4 llaves públicas |
| `minSignatures` | 1 | Cuántas llaves distintas deben haber firmado |
| `manifestUrl`, `caCert`, `headers` | — | Las cabeceras solo se mandan al servidor del manifiesto, nunca a otro |
| `allowInsecure` | no | Permite `http://` o no comprobar el certificado. La firma se exige igual |
| `httpTimeoutMs`, `tlsRxBuffer` | 15 s, 16384 | El segundo, solo en ESP8266 |
| `channel` | `estable` | Canal que sigue el equipo |
| `deviceId` | MAC | Con él se reparte el porcentaje |
| `checkEveryMs`, `firstCheckMs`, `jitterPercent` | 6 h, 15 s, 10 % | Cuándo revisar. 0 en el primero = solo con `check()` |
| `autoInstall`, `autoReboot` | sí, sí | Apágalas para pedir permiso al usuario |
| `allowDowngrade` | no | Aceptar versiones anteriores firmadas |
| `allowFilesystem` | no | Aceptar imágenes de LittleFS/SPIFFS |
| `downloadRetries`, `retryDelayMs`, `stallTimeoutMs` | 5, 2 s, 20 s | Tolerancia a cortes |
| `trialMs`, `stableMs`, `maxAttempts`, `manualConfirm` | 10 min, 30 s, 3, no | Periodo de prueba |
| `maxManifestBytes` | 16384 (4096 en ESP8266) | Unos 700 bytes por versión publicada |
| `healthy`, `canInstall`, `cancelled`, `feed`, `onProgress`, `onEvent` | — | Funciones tuyas. `feed` es para alimentar el watchdog |

**Métodos:** `check()`, `offer()`, `install()`, `beginWrite()`/`write()`/`endWrite()`/`abortWrite()`, `confirm()`, `revert()`, `reboot()`, `forgetFailures()`, `package()`, `canRollback()`.

`handle()`, `check()` e `install()` **bloquean** mientras descargan. Si usas watchdog, dale al menos 60 s y define `feed`.

## Casos especiales

**Por MQTT, BLE o SD.** Pasa el manifiesto con `offer(texto, largo)`. Si responde `Ok`, llama a `beginWrite()`, luego a `write()` con los trozos en orden y al final a `endWrite()`. No lo hagas dentro del aviso de tu librería MQTT: guarda el mensaje y procésalo en `loop()`.

**Cambiar de llave.**
1. Crea la nueva y publica una versión firmada con la vieja que confíe en las dos: `c.keys = {VIEJA, NUEVA}`.
2. Cuando todos los equipos la tengan, firma con la nueva y quita la vieja.

Los equipos que se salten el paso 1 solo se podrán actualizar por cable. `--desde` obliga a pasar por esa versión, y para un `.bin` que ya solo confía en la nueva, firma con las dos: `--llave vieja --llave nueva --llave-saliente`.

**Archivos (LittleFS/SPIFFS).** Se escriben encima de los actuales: **no hay respaldo ni regreso**, y un corte a la mitad los deja dañados hasta la siguiente instalación. Desmonta el sistema de archivos en `Event::Installing`. Se firman con `--archivos --producto P --hardware H --version V`; usa `--desde` si dependen de cierto firmware.

## Seguridad

Protege contra alguien que controle tu servidor, tu red o tu dominio: sin la llave privada no puede instalar nada. **No** protege contra:

- Quien robe tu llave privada y su contraseña.
- Quien tenga el equipo en la mano y lo grabe por USB. Para eso están Secure Boot y el cifrado de flash del ESP32, que OtaFirme no activa.
- Quien controle el servidor y decida *no* ofrecer una versión, o cambie el porcentaje o la dirección, que no van firmados.

## Otras opciones que conviene conocer

Revisado en diciembre de 2026, según su propia documentación:

| | OtaFirme | [esp32FOTA](https://github.com/chrisjoyce911/esp32FOTA) | [ESP32-OTA-Pull](https://github.com/mikalhart/ESP32-OTA-Pull) | [ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) (gratuita) |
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

**Lo que OtaFirme no hace:** actualizaciones diferenciales, firmware comprimido, cifrado del `.bin`, panel con el estado de todos los equipos, ni transportes MQTT/BLE ya hechos.

## Desarrollo

```bash
python3 test/run.py                    # pruebas del motor y de la herramienta, en la computadora
python3 test/compilar/compilar.py n2   # compila los ejemplos (n2, n3, n4, 8266 o un chip: n3-c6)
QEMU=... python3 test/qemu/probar.py   # regreso automático en el emulador del ESP32
```

El formato del manifiesto está en [docs/FORMATO.md](docs/FORMATO.md). Para otra plataforma, implementa `Flash`, `Source` y `Platform` de [`engine.h`](src/otafirme/engine.h).

Licencia MIT.
