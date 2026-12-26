# Cambios

## 0.3.0

- `sureota.py new NOMBRE --arduino`: crea un sketch listo para Arduino IDE. Guía nueva en español e inglés.
- **Corrección:** `sign` rechaza el `.merged.bin` que exporta Arduino IDE. En ESP32-C3 y S3 lo firmaba como si fuera válido.
- Los ejemplos explican cómo crear `ota_key.h` cuando falta.
- Ejemplos `Minimo` y `PortalLocal`: en ESP8266 preparan LittleFS, donde se guarda el estado.
- `keywords.txt`: colores en Arduino IDE.

## 0.2.0

- `sureota.py new`: crea un proyecto completo, listo para grabar.
- `SureOTAPanel`: avisa a SureOTA Pro la versión y el estado de cada equipo. Es opcional.
- `sureota.py upload`: sube versiones firmadas al panel.
- Ejemplo `ConPanel`.
- Documentación en inglés.
- **La herramienta y los errores ahora están en inglés:** `create-key`, `sign`, `rollout`, `withdraw`, `verify`, `upload`, `serve`; `bad_signature`, `up_to_date`… Los comandos en español siguen funcionando.
- **Cambia lo predeterminado:** el canal es `stable` (antes `estable`), la carpeta es `publish/` y las llaves nuevas se llaman `OTA_KEY_…`. Si instalaste equipos con la 0.1.0, pon `c.channel = "estable"` y firma con `--channel estable`; si no, dejarían de encontrar versiones.
- Motor: `observe()`, `channel()` y `failedVersion()`.

## 0.1.0

Primera versión: motor, ESP32 (Arduino 2, 3 y 4), ESP8266, herramienta de firma y tres ejemplos. Sin probar en placas reales.
