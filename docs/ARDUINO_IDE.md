# Arduino IDE

De cero a tu primera actualización, en tu red local. Necesitas Arduino IDE 2, un ESP32 o ESP8266 con su cable USB, Python 3.8+ y `openssl`.

> Comprobado: los ejemplos y el sketch de esta guía compilan con el `arduino-cli` de Arduino IDE 2.3.11 y los núcleos ESP32 3.3.12 y ESP8266 3.1.2. Falta probarlo en placas reales.

## 1. Instala la librería

1. En **Herramientas > Placa > Gestor de placas**, instala **esp32** (de Espressif). Para ESP8266, agrega antes `https://arduino.esp8266.com/stable/package_esp8266com_index.json` en **Preferencias > URLs adicionales**.
2. En el **Gestor de librerías**, instala **ArduinoJson** 7.2 o posterior. Al instalar por ZIP, el IDE no la agrega solo.
3. Descarga el [ZIP de SureOTA](https://github.com/flashstacks06/SureOTA/archive/refs/heads/main.zip) y elígelo en **Programa > Incluir librería > Añadir biblioteca .ZIP**.

Si **SureOTA** ya aparece en el Gestor de librerías, instálala desde ahí: incluye ArduinoJson y te ahorras los pasos 2 y 3.

La herramienta de firma viene en la librería, en `tools/sureota.py`. La carpeta está dentro de `libraries`, en la ubicación de tus sketches (la ves en **Preferencias**; suele ser `Documentos/Arduino`).

## 2. Crea el sketch

En una terminal, dentro de la carpeta de tus sketches:

```bash
python3 libraries/SureOTA/tools/sureota.py new mi-producto --arduino
```

Si la carpeta de la librería tiene otro nombre, ajústalo. En Windows usa `python`. Te pide una contraseña para la llave y los datos de tu Wi-Fi, y crea:

| Archivo | Qué es |
|---|---|
| `mi-producto/mi-producto.ino` | El sketch |
| `mi-producto/ota_key.h` | Tu llave pública |
| `mi-producto/wifi_config.h` | Tu Wi-Fi, solo para pruebas |
| `~/.sureota/mi-producto.pem` | Tu llave **privada**. Guarda una copia fuera de la computadora |

Si vas a usar más de un tipo de placa, dale a cada uno su nombre con `--board`, por ejemplo `--board riego-c3`. Ese nombre decide qué firmware recibe cada equipo.

## 3. Graba la versión 1.0.0 por cable

1. Abre `mi-producto.ino` y elige tu placa y puerto.
2. En ESP32, elige en **Herramientas > Partition Scheme** una opción con OTA. **Ni «Huge APP» ni «No OTA»**: sin dos espacios para el programa no hay actualizaciones.
3. Pulsa **Subir** y deja abierto el Monitor Serie a 115200.

## 4. Manda la 1.1.0 por Wi-Fi

1. Cambia `"1.0.0"` por `"1.1.0"` en el sketch.
2. Elige **Programa > Exportar binario compilado**. El IDE crea `build/` con una carpeta por placa, por ejemplo `build/esp32.esp32.esp32/`.
3. Firma y publica:

```bash
cd mi-producto
python3 ../libraries/SureOTA/tools/sureota.py send
```

Firma siempre el que termina en **`.ino.bin`**. El `.merged.bin` contiene la flash completa y solo sirve por cable; la herramienta lo rechaza.

La placa debe estar en la misma red que tu computadora. Se actualiza en cosa de un minuto y el monitor muestra «Version 1.1.0».

## Usar un ejemplo o tu propio sketch

Los ejemplos están en **Archivo > Ejemplos > SureOTA**. No traen llave, así que no compilan tal cual:

1. Guárdalo en tu carpeta con **Archivo > Guardar como**.
2. Crea la llave junto al `.ino`:

```bash
python3 libraries/SureOTA/tools/sureota.py create-key my-product --out Minimal/ota_key.h
```

3. Vuelve a abrir el sketch para ver el archivo nuevo.

Para tu propio sketch es igual: crea la llave y copia lo que necesites del ejemplo `Minimal`.

## Después

Para equipos reales, [publica con HTTPS](PUBLICAR.md), quita `allowInsecure` y completa las [pruebas en placa](PRUEBAS_EN_PLACA.md). Si algo falla, mira [Problemas comunes](PROBLEMAS.md).

## Sin firmar

Para empezar sin llaves ni contraseña, agrega `--unsigned` a `new --arduino`. El paso de `send` es igual. Ver [lo que pierdes](SEGURIDAD.md#sin-firma).
