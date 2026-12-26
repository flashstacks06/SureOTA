# Step-by-step guide

From zero to your first update, on your local network and without a server. You need an ESP32 or ESP8266, its USB cable, PlatformIO, Python 3.8+ and `openssl`.

> **Starting from scratch?** `sureota.py new my-product` does steps 1 to 3 for you: see the [quick start](../../README.md#quick-start). This guide is for adding SureOTA to your own project and understanding each part.

## 1. Download the library

```bash
git clone https://github.com/flashstacks06/SureOTA.git
```

In your project's `platformio.ini`:

```ini
[env:my_board]
platform = espressif32
board = esp32dev
framework = arduino
lib_deps = symlink:///path/to/SureOTA
```

On ESP8266 use `platform = espressif8266` and your board. In the Arduino IDE, copy the folder to `Arduino/libraries` and install **ArduinoJson 7** from the library manager.

## 2. Create your key

```bash
python3 /path/to/SureOTA/tools/sureota.py create-key my-product --out src/ota_key.h
```

It asks for a password three times: twice to choose it and once to extract the public part.

| File | What it is | Commit it? |
|---|---|---|
| `~/.sureota/my-product.pem` | **Private** key | **Never.** Keep a copy outside your computer |
| `~/.sureota/my-product.pub.pem` | Public key | You can |
| `src/ota_key.h` | The public key, ready for C++ | Yes |

## 3. Flash version 1.0.0 by cable

Find your computer's address on the network (for example `192.168.1.50`) and start from this `src/main.cpp`:

```cpp
#include <Arduino.h>
#include <SureOTA.h>
#include <WiFi.h>  // on ESP8266: <ESP8266WiFi.h>
#include "ota_key.h"

SureOTA ota;

void setup() {
  Serial.begin(115200);
  WiFi.begin("YOUR_NETWORK", "YOUR_PASSWORD");

  SureOTAConfig c;
  c.identity = SUREOTA_ID("my-product", "board-v1", "1.0.0");
  c.keys = {OTA_KEY_MY_PRODUCT};
  c.manifestUrl = "http://192.168.1.50:8000/manifest.json";
  c.allowInsecure = true;  // ONLY for this test on your network
  c.checkEveryMs = 60000;
  c.onEvent = [](sureota::Event e, sureota::Error err) {
    Serial.printf("%s: event %d, %s\n", ota.version().c_str(), (int)e, sureota::errorText(err));
  };
  sureota::Error e = ota.begin(c);
  Serial.printf("Version %s, start: %s\n", ota.version().c_str(), sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
}
```

`identity` holds three values: the **product**, the **board** (change it if you change pins or chip) and the **version**, always with three numbers.

```bash
pio run -t upload && pio device monitor
```

## 4. Sign 1.1.0

Change `"1.0.0"` to `"1.1.0"`, compile **without flashing** and sign:

```bash
pio run
python3 /path/to/SureOTA/tools/sureota.py sign .pio/build/my_board/firmware.bin --key my-product
```

![Tool output when signing, verifying and changing the percentage](../img/terminal.png)

This creates the `publish/` folder with the `.bin` and `manifest.json`.

## 5. Watch it update

```bash
python3 /path/to/SureOTA/tools/sureota.py serve --lan
```

Within a minute or two, the monitor should show the events `Available` (0), `Installing` (2) and `Installed` (3), a restart with "Version 1.1.0" and, about 45 seconds later, `Confirmed` (5).

## 6. Cause a failure (ESP32)

It is worth seeing before you rely on it. Set the version to `1.2.0` with `abort();` at the end of `setup()`, compile and sign. The device installs it, crashes, returns to 1.1.0 and reports `Reverted` (6). On the third attempt it blocks that version.

To continue, publish the fix as `1.2.1`.

## 7. Go to production

1. Upload the `publish/` folder to a server with HTTPS: [Publishing](PUBLISHING.md).
2. Put that address in `manifestUrl`, the root certificate in `caCert`, and **remove `allowInsecure`**.
3. Set `checkEveryMs` back to something reasonable (the default is 6 hours).
4. Complete the [on-board tests](BOARD_TESTS.md).
