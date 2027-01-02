**English** · [Español](README.es.md)

![SureOTA: signed over-the-air updates for ESP32 and ESP8266](docs/en/img/portada.svg)

[![tests](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml/badge.svg)](https://github.com/flashstacks06/SureOTA/actions/workflows/pruebas.yml) [![MIT license](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

Arduino library for updating devices over the internet without the fear of bricking them. By default a device only installs what **you signed** and, if it is an ESP32 and the new version fails, it **goes back to the previous one by itself**.

▶ **[Watch the video](docs/video/SureOTA-en.mp4)** (79 seconds).

> **Early release, not yet tested on physical boards.** The engine has automated tests, automatic rollback was tested in Espressif's emulator (ESP32), and the examples compile. Before using it on devices you cannot reach with a cable, complete the [on-board test list](docs/en/BOARD_TESTS.md).

## Quick start

![Three steps: create the project, flash it by cable once, then send updates over Wi-Fi](docs/en/img/pasos.svg)

You need [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html), Python 3.8+, `openssl` and an ESP32 or ESP8266 with its USB cable. No server: for this test your computer is the server.

**1. Create the project.** It asks you for a key password and your Wi-Fi (2.4 GHz).

```bash
git clone https://github.com/flashstacks06/SureOTA.git
python3 SureOTA/tools/sureota.py new my-product          # other boards: --board esp32-s3-devkitc-1, d1_mini…
```

**2. Flash it by cable**, only this once. Leave the monitor open.

```bash
cd my-product
pio run -t upload -t monitor
```

You should see `Version 1.0.0, start: …` in the monitor.

**3. Send an update.** Change `"1.0.0"` to `"1.1.0"` in `src/main.cpp` and, in another terminal, inside `my-product`:

```bash
python3 ../SureOTA/tools/sureota.py send
```

`send` asks for your key password. Keep it running, with the board on the same network as your computer. The test project checks every 30 seconds, and the monitor shows, in order:

```text
OTA: new version available (…)
OTA: installing (…)
OTA: installed, restarting (…)
Version 1.1.0, start: …
```

On ESP32, `OTA: confirmed: the new version works` follows once it passes its trial.

> **Keep a copy of your private key** (`~/.sureota`) outside your computer. Without it you will not be able to update your devices over the internet again.

That is a test on your own network. For real devices, [publish over HTTPS](docs/en/PUBLISHING.md).

### Which one is your case?

| I want to… | Go here |
|---|---|
| Use the **Arduino IDE** | [Arduino IDE guide](docs/en/ARDUINO_IDE.md) |
| Add it to **a project I already have** | [Step-by-step guide](docs/en/GUIDE.md) |
| Just **upload a `.bin` from the browser** | [`LocalPortal` example](examples/LocalPortal/LocalPortal.ino) (unsigned as written; set a password) |
| Start **without signing keys** | `new my-product --unsigned` — anyone who controls the server or your network can then install anything ([details](docs/en/SECURITY.md#without-signatures)) |

## What it looks like in your code

The essential part, for an ESP32. `ota_key.h` is the file with your public key that `new` or `create-key` writes for you.

```cpp
#include <SureOTA.h>
#include <WiFi.h>
#include "ota_key.h"

SureOTA ota;

// paste your server's root certificate (PEM)
const char* ROOT_CA = "-----BEGIN CERTIFICATE-----\n...";

void setup() {
  Serial.begin(115200);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");   // what this device is
  c.keys = {OTA_KEY_MY_PRODUCT};                                // whose updates it accepts
  c.manifestUrl = "https://example.com/ota/manifest.json";      // where it looks for them
  c.caCert = ROOT_CA;                                           // to check that the server is yours
  c.onEvent = [](sureota::Event e, sureota::Error err) { Serial.printf("OTA: event %d, %s\n", (int)e, sureota::errorText(err)); };
  sureota::Error e = ota.begin(c);
  if (e != sureota::Error::Ok) Serial.println(sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();   // does everything else
  // your code
}
```

Full version with error messages and other chips: [`Minimal`](examples/Minimal/Minimal.ino).

## How it works

![You sign on your computer, the server only stores files, and the device checks the signature before installing](docs/en/img/flujo.svg)

The new version starts **on trial** (ESP32). If it does not prove that it works, the device returns to the previous one:

![The new version is confirmed after working for 30 seconds in a row; if it fails, the device goes back, and the third failure blocks that version](docs/en/img/prueba.svg)

### Signing from the terminal

![Tool output when signing a version for 10% of devices, verifying it and raising it to 100%](docs/img/terminal.png)

For real releases you can sign for a few devices first, check the result with `verify` and then raise the percentage. See [Publishing](docs/en/PUBLISHING.md).

## What you get

- **Signatures on by default** (ECDSA P-256), checked *before* erasing flash. You can turn them off explicitly.
- **Automatic rollback** on ESP32, and blocking of a version that fails 3 times.
- **Percentage rollout:** 10% today, 100% tomorrow, without signing again.
- **Channels** (`stable`, `beta`…), several products and boards in one manifest.
- **Downloads that resume** after a dropped connection.
- **Key rotation** without losing devices, and optional multiple signatures.
- **Update from the browser:** `SureOTAPortal` adds an `/update` page to the device in three lines, with your own title and color. There is also a version for ESPAsyncWebServer (ESP32).
- **Any transport:** HTTP(S) included; SD, MQTT or BLE with a few lines.
- **No interruptions:** you decide when it may install and restart.
- **No special server:** you publish a folder of files.
- **Optional dashboard:** [SureOTA Pro](#free-library-and-paid-panel) shows every board and its version (paid, coming soon).

## Free library and paid panel

The library is free and complete: it signs, updates and rolls back without the panel. **[SureOTA Pro](https://flashstacks06.github.io/SureOTA/)** is a paid dashboard for when you have many boards and want to see what is happening.

[![SureOTA Pro: list of boards with status, version and last event](docs/panel.png)](https://flashstacks06.github.io/SureOTA/)

*Simulated boards.*

| | SureOTA (this library) | SureOTA Pro |
|---|---|---|
| Signatures, rollback on ESP32, percentages and channels | Yes | Yes, it uses the library |
| Publishing | Files and terminal | Also from the browser |
| Which version each board has and which are online | No | Yes |
| Failures and history of each board | No | Yes |
| Change the percentage, stop or withdraw a version | Terminal | One button |
| Users with login | No | Yes: administrator or view only |
| Where it runs | Any file server | Your own server, with Node.js 24 |
| Price | Free, MIT | US$149, one payment, unlimited boards |

**The panel is not on sale yet.** [See what it does and try the simulation](https://flashstacks06.github.io/SureOTA/).

## Compatibility

| Board | Signed updates | Goes back by itself if it fails |
|---|---|---|
| ESP32 family | ✅ | ✅ |
| ESP8266 | ✅ | ❌ |
| Raspberry Pi Pico W / Pico 2 W | ✅ | ❌ |

**Not yet tested on physical boards;** automatic rollback was only tested in the ESP32 emulator. On ESP8266 and Pico, a version that does not boot can only be fixed by cable.

Every ESP32 needs a partition table with **two** app slots (`ota_0` and `ota_1`). Most default tables have them; `huge_app` does not.

<details>
<summary><b>Chip-by-chip build results</b></summary>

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
| Raspberry Pi Pico W and Pico 2 W ([arduino-pico](https://github.com/earlephilhower/arduino-pico) core) | Compiles, no automatic rollback | | |

The official PlatformIO platform only ships Arduino 2. For newer chips use [pioarduino](https://github.com/pioarduino/platform-espressif32) or the Arduino IDE.

</details>

![The ESP32 keeps the previous version in another partition; the ESP8266 replaces it on restart](docs/en/img/copias.svg)

<details>
<summary><b>ESP8266 and Pico W / Pico 2 W: limits and setup</b></summary>

**The ESP8266 cannot roll back by itself.** On restart it copies the new version over the old one, so there is no backup. Signature, hash, percentage and channels work the same, but a signed version that does not boot can only be fixed by cable. Test longer with few devices. Also:

- It needs the time (`configTime`) to check the server's certificate.
- It stores its state in LittleFS: call `LittleFS.begin()` before `ota.begin()`. SureOTA never formats it.
- With HTTPS it uses around 30 KB of free memory during the download (estimated, not measured).
- The new firmware must fit in the free space next to the current one.

**Pico W and Pico 2 W** cannot roll back either: what is said above about the ESP8266's backup, time and LittleFS applies to them. Also:

- Create the project with `new my-product --board rpipicow` (or `rpipico2w`): it reserves the LittleFS space where the new version waits for the restart. Do not change that size between versions.
- In your own PlatformIO project add `lib_ignore = iLabs Hearth`.
- They do not accept file system images, which would erase that space and SureOTA's state.

</details>

## Documentation

| | |
|---|---|
| [Step-by-step guide](docs/en/GUIDE.md) | From zero to your first update |
| [Arduino IDE](docs/en/ARDUINO_IDE.md) | Install the library, export the `.bin` and send your first update |
| [Publishing](docs/en/PUBLISHING.md) | Where to upload, percentages, channels, withdrawing a version |
| [Trial and rollback](docs/en/ROLLBACK.md) | How it decides whether the new version works |
| [Recipes](docs/en/RECIPES.md) | SD, MQTT, BLE, local portal, key rotation, file images, watchdog |
| [Reference](docs/en/REFERENCE.md) | Options, methods, events and the tool |
| [Troubleshooting](docs/en/TROUBLESHOOTING.md) | What to do about each error |
| [Security](docs/en/SECURITY.md) | What it protects against and what it does not |
| [Manifest format](docs/en/FORMAT.md) | For building your own tools |
| [On-board tests](docs/en/BOARD_TESTS.md) | Checklist before selling devices |
| [Contributing](docs/en/CONTRIBUTING.md) | Running the tests and adding platforms |

Examples: [`Minimal`](examples/Minimal/Minimal.ino) (minimal), [`Full`](examples/Full/Full.ino) (full), [`LocalPortal`](examples/LocalPortal/LocalPortal.ino) (update from the browser), [`AsyncPortal`](examples/AsyncPortal/AsyncPortal.ino) (the same on ESPAsyncWebServer), [`NoSignature`](examples/NoSignature/NoSignature.ino) (no keys), [`ButtonInstall`](examples/ButtonInstall/ButtonInstall.ino) (install on button press), [`HealthCheck`](examples/HealthCheck/HealthCheck.ino) (your own health check), [`FromSDCard`](examples/FromSDCard/FromSDCard.ino) (from an SD card) and [`WithPanel`](examples/WithPanel/WithPanel.ino) (with panel).

## Other options worth knowing

<details>
<summary><b>Comparison with other libraries</b></summary>

Checked in December 2026, according to their own documentation:

| | SureOTA | [esp32FOTA](https://github.com/chrisjoyce911/esp32FOTA) | [ESP32-OTA-Pull](https://github.com/mikalhart/ESP32-OTA-Pull) | [ElegantOTA](https://github.com/ayushsharma82/ElegantOTA) (free) |
|---|---|---|---|---|
| Firmware signature | On by default | Optional | Not mentioned | No (MD5) |
| Managed automatic rollback | Yes (ESP32) | Not mentioned | Not mentioned | Not mentioned |
| Percentage of devices | Yes | Not mentioned | No; by MAC | No |
| File system image | Yes | Yes | Not mentioned | Yes |
| Compressed firmware | No | Yes | Not mentioned | Not mentioned |
| Ready-made web page | Yes | Yes | No | Yes |
| RP2040 / RP2350 | Yes, with Wi-Fi (new) | No | No | Yes |
| Time in use | New | Years | Years | Years |

If you only want a page to upload a `.bin` at your desk, both work; ElegantOTA has years of use behind it.

</details>

**What SureOTA does not do:** differential updates, compressed firmware, `.bin` encryption, or ready-made MQTT/BLE transports. To see the state of every device there is [SureOTA Pro](#free-library-and-paid-panel).

## License

[MIT](LICENSE)
