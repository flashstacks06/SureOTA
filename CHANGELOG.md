# Cambios

## Sin publicar

- Raspberry Pi Pico W (RP2040) y Pico 2 W (RP2350), con el núcleo arduino-pico y sin regreso automático. `sureota.py new --board rpipicow` o `rpipico2w`; `sign` y `send` aceptan su `.bin`.
- `SureOTAPortal`: página en el equipo para actualizar desde el navegador, con progreso y contraseña. Sin firma basta el `.bin`; con llaves pide también el manifiesto.
- El portal también puede, si lo activas: instalar desde una dirección, escribir LittleFS/SPIFFS, usar tu título y color, apagarse en marcha y abrirse sin contraseña.
- `SureOTAAsyncPortal`: el mismo portal sobre ESPAsyncWebServer, solo en ESP32.
- Motor: `beginUpload()`, `installFrom()` y `queueInstall()` instalan sin manifiesto (solo con `allowUnsigned`).
- **Cambia:** cada `Installing` termina en un solo `Installed` o `Failed`, también con `install()`, `endWrite()` y `abortWrite()`. Antes solo los avisaba `handle()`.
- El ejemplo `LocalPortal` usa `SureOTAPortal` y ahora viene sin firma.
- Firma opcional: `c.allowUnsigned`, `new --unsigned` y `sign --unsigned`. Sigue activada de fábrica.
- `sureota.py send`: compila, publica y sirve en un paso, desde la carpeta del proyecto.
- `verify` ya no exige `--public-key` para lo que va sin firma (lo marca `UNSIGNED`).
- Todos los ejemplos están en inglés. `Minimo`, `Completo`, `PortalLocal` y `ConPanel` ahora se llaman `Minimal`, `Full`, `LocalPortal` y `WithPanel`, y usan `my-product` / `OTA_KEY_MY_PRODUCT`.
- Ejemplos nuevos: `NoSignature`, `ButtonInstall`, `HealthCheck` y `FromSDCard`.
- En ESP32 con regreso automático, un error de estado al iniciar bloquea las instalaciones y mantiene la vigilancia de la prueba.
- `begin()` conserva la configuración durante una escritura, una prueba o un reinicio pendiente.
- El límite de intentos también se aplica a reintentos directos. Si falla el guardado de `forgetFailures()`, se conserva el bloqueo.
- La confirmación automática y manual caduca al alcanzar `trialMs`. En equipos con regreso automático, la confirmación automática requiere `stableMs < trialMs`.
- El ejemplo Completo deja desactivada la escritura del sistema de archivos por defecto.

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
