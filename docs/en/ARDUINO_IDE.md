# Arduino IDE

From zero to your first update, on your local network. You need Arduino IDE 2, an ESP32 or ESP8266 with its USB cable, Python 3.8+ and `openssl`.

> Checked: the examples and the sketch in this guide compile with the `arduino-cli` from Arduino IDE 2.3.11 and the ESP32 3.3.12 and ESP8266 3.1.2 cores. Not yet tested on physical boards.

## 1. Install the library

1. In **Tools > Board > Boards Manager**, install **esp32** (by Espressif). For ESP8266, first add `https://arduino.esp8266.com/stable/package_esp8266com_index.json` in **Preferences > Additional boards manager URLs**.
2. In the **Library Manager**, install **ArduinoJson** 7.2 or later. The IDE does not add it for you when installing from a ZIP.
3. Download the [SureOTA ZIP](https://github.com/flashstacks06/SureOTA/archive/refs/heads/main.zip) and choose it in **Sketch > Include Library > Add .ZIP Library**.

If **SureOTA** already appears in the Library Manager, install it from there: it includes ArduinoJson and you can skip steps 2 and 3.

The signing tool comes with the library, in `tools/sureota.py`. The library folder is inside `libraries`, in your sketchbook location (shown in **Preferences**; usually `Documents/Arduino`).

## 2. Create the sketch

In a terminal, inside your sketchbook folder:

```bash
python3 libraries/SureOTA/tools/sureota.py new my-product --arduino
```

If the library folder has another name, adjust it. On Windows use `python`. It asks for a key password and your Wi-Fi details, and creates:

| File | What it is |
|---|---|
| `my-product/my-product.ino` | The sketch |
| `my-product/ota_key.h` | Your public key |
| `my-product/wifi_config.h` | Your Wi-Fi, for testing only |
| `~/.sureota/my-product.pem` | Your **private** key. Keep a copy outside your computer |

To skip keys and signing, add `--unsigned` ([what you give up](SECURITY.md#without-signatures)).

If you will use more than one type of board, give each its own name with `--board`, for example `--board garden-c3`. That name decides which firmware each device receives.

## 3. Flash version 1.0.0 by cable

1. Open `my-product.ino` and choose your board and port.
2. On ESP32, choose an option with OTA in **Tools > Partition Scheme**. **Neither "Huge APP" nor "No OTA"**: without two app slots there are no updates.
3. Press **Upload** and leave the Serial Monitor open at 115200.

## 4. Send 1.1.0 over Wi-Fi

1. Change `"1.0.0"` to `"1.1.0"` in the sketch.
2. Choose **Sketch > Export Compiled Binary**. The IDE creates `build/` with one folder per board, for example `build/esp32.esp32.esp32/`.
3. Publish (`send` picks your key and signs; if there are builds for several boards, pass the `.bin`):

```bash
cd my-product
python3 ../libraries/SureOTA/tools/sureota.py send
```

Always sign the one that ends in **`.ino.bin`**. The `.merged.bin` holds the whole flash and only works by cable; the tool rejects it.

The board must be on the same network as your computer. It updates in about a minute and the monitor shows "Version 1.1.0".

## Using an example or your own sketch

The examples are in **File > Examples > SureOTA**. They do not include a key, so they do not compile as they are:

1. Save it in your own folder with **File > Save As**.
2. Create the key next to the `.ino`. The examples expect the name `my-product`:

```bash
python3 libraries/SureOTA/tools/sureota.py create-key my-product --out Minimal/ota_key.h
```

3. Open the sketch again to see the new file.

For your own sketch it is the same: create the key and copy what you need from the `Minimal` example.

## Next

For real devices, [publish over HTTPS](PUBLISHING.md), remove `allowInsecure` and complete the [on-board tests](BOARD_TESTS.md). If something fails, see [Troubleshooting](TROUBLESHOOTING.md).
