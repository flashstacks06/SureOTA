# Cambios

## 0.2.0

- `sureota.py new`: crea un proyecto completo, listo para grabar.
- `SureOTAPanel`: avisa a SureOTA-Panel la versión y el estado de cada equipo. Es opcional.
- `sureota.py upload`: sube versiones firmadas al panel.
- Ejemplo `ConPanel`.
- Documentación en inglés.
- **La herramienta y los errores ahora están en inglés:** `create-key`, `sign`, `rollout`, `withdraw`, `verify`, `upload`, `serve`; `bad_signature`, `up_to_date`… Los comandos en español siguen funcionando.
- **Cambia lo predeterminado:** el canal es `stable` (antes `estable`), la carpeta es `publish/` y las llaves nuevas se llaman `OTA_KEY_…`. Si instalaste equipos con la 0.1.0, pon `c.channel = "estable"` y firma con `--channel estable`; si no, dejarían de encontrar versiones.
- Motor: `observe()`, `channel()` y `failedVersion()`.

## 0.1.0

Primera versión: motor, ESP32 (Arduino 2, 3 y 4), ESP8266, herramienta de firma y tres ejemplos. Sin probar en placas reales.
