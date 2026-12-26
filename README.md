**English** · [Español](README.es.md)

![SureOTA: signed over-the-air updates for ESP32 and ESP8266](docs/en/img/portada.svg)

[![tests](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml/badge.svg)](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml) [![MIT license](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

Arduino library for updating devices over the internet without the fear of bricking them. A device only installs what **you signed** and, if it is an ESP32 and the new version fails, it **goes back to the previous one by itself**.

> **Early release, not yet tested on physical boards.** The engine has automated tests, automatic rollback was tested in Espressif's emulator (ESP32), and the examples compile. Before using it on devices you cannot reach with a cable, complete the [on-board test list](docs/en/BOARD_TESTS.md).

## How it works

![You sign on your computer, the server only stores files, and the device checks the signature before installing](docs/en/img/flujo.svg)

The new version starts **on trial** (ESP32). If it does not prove that it works, the device returns to the previous one:

![The new version is confirmed after working for 30 seconds in a row; if it fails, the device goes back, and the third failure blocks that version](docs/en/img/prueba.svg)

## What you get

- **Mandatory signatures** (ECDSA P-256), checked *before* erasing flash.
- **Automatic rollback** on ESP32, and blocking of a version that fails 3 times.
- **Percentage rollout:** 10% today, 100% tomorrow, without signing again.
- **Channels** (`estable`, `beta`…), several products and boards in one manifest.
- **Downloads that resume** after a dropped connection.
- **Key rotation** without losing devices, and optional multiple signatures.
- **Any transport:** HTTP(S) included; SD, MQTT or BLE with a few lines.
- **No interruptions:** you decide when it may install and restart.
- **No special server:** you publish a folder of files.

## Getting started

You need Python 3.8+ and `openssl`. The [step-by-step guide](docs/en/GUIDE.md) takes you from zero to your first update.

```ini
; platformio.ini
lib_deps = https://github.com/flashstacks06/SureOTA.git#v0.1.0
```

```bash
python3 tools/sureota.py crear-llave my-product --salida src/ota_key.h   # create a key
```

```cpp
#include <SureOTA.h>
#include "ota_key.h"

SureOTA ota;

void setup() {
  // ... connect to Wi-Fi ...
  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.keys = {OTA_LLAVE_MY_PRODUCT};
  c.manifestUrl = "https://example.com/ota/manifest.json";
  c.caCert = ROOT_CERTIFICATE;
  ota.begin(c);
}

void loop() { ota.handle(); }
```

To publish the next version, raise the number, compile and sign:

```bash
python3 tools/sureota.py firmar firmware.bin --llave my-product --porcentaje 10   # sign, for 10% of devices
python3 tools/sureota.py porcentaje 1.1.0 100                                     # later, for all of them
```

> **The tool's commands, its messages and the error names are in Spanish.** The [reference](docs/en/REFERENCE.md#tool) translates every command and option, and [troubleshooting](docs/en/TROUBLESHOOTING.md) every error.

> **Keep a copy of your private key** (`~/.sureota`) outside your computer. Without it you will not be able to update your devices over the internet again.

## Compatibility

"Compiles" means the examples were built for that chip, not that they were tested on a board.

| Chip | Arduino 2.0.17 | Arduino 3.3.13 | Arduino 4.0.0 |
|---|---|---|---|
| ESP32 | Compiles and passes in the emulator | Compiles | Compiles |
| ESP32-S2, S3, C3 | Compiles | Compiles | Compiles |
| ESP32-C5, C6, P4 | Not available | Compiles | Compiles |
| ESP32-H2 (no Wi-Fi: needs another network) | Not available | Compiles | Compiles |
| ESP32-S31 | Not available | Not available | Compiles |
| ESP32-C2, C61 | Not available | Not built | Not built |
| ESP8266 (core 3.1.2) | Compiles, no automatic rollback | | |

The official PlatformIO platform only ships Arduino 2. For newer chips use [pioarduino](https://github.com/pioarduino/platform-espressif32) or the Arduino IDE.

![The ESP32 keeps the previous version in another partition; the ESP8266 replaces it on restart](docs/en/img/copias.svg)

**The ESP8266 cannot roll back by itself.** On restart it copies the new version over the old one, so there is no backup. Signature, hash, percentage and channels work the same, but a signed version that does not boot can only be fixed by cable. Test longer with few devices. Also:

- It needs the time (`configTime`) to check the server's certificate.
- It stores its state in LittleFS: call `LittleFS.begin()` before `ota.begin()`. SureOTA never formats it.
- With HTTPS it uses around 30 KB of free memory during the download (estimated, not measured).
- The new firmware must fit in the free space next to the current one.

Every ESP32 needs a partition table with **two** app slots (`ota_0` and `ota_1`). Most default tables have them; `huge_app` does not.

## Documentation

| | |
|---|---|
| [Step-by-step guide](docs/en/GUIDE.md) | From zero to your first update |
| [Publishing](docs/en/PUBLISHING.md) | Where to upload, percentages, channels, withdrawing a version |
| [Trial and rollback](docs/en/ROLLBACK.md) | How it decides whether the new version works |
| [Recipes](docs/en/RECIPES.md) | SD, MQTT, BLE, local portal, key rotation, file images, watchdog |
| [Reference](docs/en/REFERENCE.md) | Options, methods, events and the tool |
| [Troubleshooting](docs/en/TROUBLESHOOTING.md) | What to do about each error |
| [Security](docs/en/SECURITY.md) | What it protects against and what it does not |
| [Manifest format](docs/en/FORMAT.md) | For building your own tools |
| [On-board tests](docs/en/BOARD_TESTS.md) | Checklist before selling devices |
| [Contributing](docs/en/CONTRIBUTING.md) | Running the tests and adding platforms |

Examples (comments in Spanish): [`Minimo`](examples/Minimo/Minimo.ino) (minimal), [`Completo`](examples/Completo/Completo.ino) (full), [`PortalLocal`](examples/PortalLocal/PortalLocal.ino) (local portal) and [`ConPanel`](examples/ConPanel/ConPanel.ino) (with panel).

## Other options worth knowing

Checked in December 2026, according to their own documentation:

| | SureOTA | [esp32FOTA](https://github.com/chrisjoyce911/esp32FOTA) | [ESP32-OTA-Pull](https://github.com/mikalhart/ESP32-OTA-Pull) | [ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) (free) |
|---|---|---|---|---|
| Firmware signature | Mandatory | Optional | Not mentioned | No (MD5) |
| Managed automatic rollback | Yes (ESP32) | Not mentioned | Not mentioned | Not mentioned |
| Percentage of devices | Yes | Not mentioned | No; by MAC | No |
| File system image | Yes | Yes | Not mentioned | Yes |
| Compressed firmware | No | Yes | Not mentioned | Not mentioned |
| Ready-made web page | Simple example | Yes | No | Yes, more complete |
| RP2040 / RP2350 | No | No | No | Yes |
| Time in use | New | Years | Years | Years |

If you only want a page to upload a `.bin` at your desk, ElegantOTA is a better choice.

**What SureOTA does not do:** differential updates, compressed firmware, `.bin` encryption, or ready-made MQTT/BLE transports. The panel showing the state of every device is a separate project: SureOTA-Panel.

## License

[MIT](LICENSE)
