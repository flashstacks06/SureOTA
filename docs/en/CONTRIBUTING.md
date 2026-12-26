# Contributing

## Tests

```bash
python3 test/run.py                     # engine and tool, on your computer
python3 test/compilar/compilar.py n2    # builds the examples
python3 test/arduino.py esp32:esp32:esp32    # the same with arduino-cli (the core must be installed)
QEMU=/path/qemu-system-xtensa python3 test/qemu/probar.py    # automatic rollback in the emulator
```

- `run.py` needs a C++ compiler, `make` and `openssl`. The first time it downloads mbedtls and ArduinoJson.
- `compilar.py` takes a core (`n2`, `n3`, `n4`, `8266`) or a chip (`n3-c6`). Cores 3 and 4 download several GB.
- The emulator is at [espressif/qemu](https://github.com/espressif/qemu/releases). The regular QEMU does not emulate the ESP32.

They all use throwaway keys. Never include a private key, not even a test one.

## How it is built

| File | Contents |
|---|---|
| `src/sureota/engine.*` | All the logic. It knows nothing about Arduino |
| `src/sureota/crypto.*` | SHA-256 and signatures (mbedtls or BearSSL) |
| `src/sureota/arduino.*` | HTTP(S) downloads and the `SureOTA` class |
| `src/sureota/esp32.cpp`, `esp8266.cpp` | Flash, state and boot for each family |
| `src/sureota/reporter.*`, `panel.cpp` | Optional reports to SureOTA Pro |
| `tools/sureota.py` | Keys, signing and manifest |

For another platform, implement `Flash`, `Source` and `Platform` from [`engine.h`](../../src/sureota/engine.h). The most delicate part: `Flash::abort()` must never leave the image active, even if it arrived complete.

## If you tried it on a board

That is what helps most right now. Open an issue with the chip, the Arduino version, the result of the [checklist](BOARD_TESTS.md) and, if you can, photos.
