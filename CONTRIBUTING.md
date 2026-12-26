# Contribuir

## Pruebas

```bash
python3 test/run.py                     # motor y herramienta, en la computadora
python3 test/compilar/compilar.py n2    # compila los ejemplos
python3 test/arduino.py esp32:esp32:esp32    # lo mismo con arduino-cli (el núcleo debe estar instalado)
QEMU=/ruta/qemu-system-xtensa python3 test/qemu/probar.py    # regreso automático en el emulador
```

- `run.py` necesita un compilador de C++, `make` y `openssl`. La primera vez descarga mbedtls y ArduinoJson.
- `compilar.py` acepta un núcleo (`n2`, `n3`, `n4`, `8266`) o un chip (`n3-c6`). Los núcleos 3 y 4 descargan varios GB.
- El emulador está en [espressif/qemu](https://github.com/espressif/qemu/releases).

Todas usan llaves desechables. Nunca incluyas una llave privada, ni siquiera de prueba.

## Cómo está hecha

| Archivo | Contenido |
|---|---|
| `src/sureota/engine.*` | Toda la lógica. No conoce Arduino |
| `src/sureota/crypto.*` | SHA-256 y firma (mbedtls o BearSSL) |
| `src/sureota/arduino.*` | Descarga HTTP(S) y clase `SureOTA` |
| `src/sureota/esp32.cpp`, `esp8266.cpp` | Flash, estado y arranque de cada familia |
| `tools/sureota.py` | Llaves, firma y manifiesto |

Para otra plataforma, implementa `Flash`, `Source` y `Platform` de [`engine.h`](src/sureota/engine.h). Lo más delicado: `Flash::abort()` nunca debe dejar activa la imagen, aunque haya llegado completa.

## Si la probaste en una placa

Es lo que más ayuda ahora. Abre un *issue* con el chip, la versión de Arduino, el resultado de la [lista](docs/PRUEBAS_EN_PLACA.md) y, si puedes, fotos.
