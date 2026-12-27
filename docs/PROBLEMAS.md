# Problemas comunes

Muestra el error con `sureota::errorText(e)`.

## Al iniciar o instalar

| Texto | Qué pasa | Qué hacer |
|---|---|---|
| `bad_config` | Identidad, llave o dirección mal puestas | Usa `SUREOTA_ID`, versión con tres números y una llave de `create-key` |
| `not_ready` | Falta `begin()` o no hay paquete elegido | Llama antes a `check()` u `offer()` |
| `insecure_connection` | Dirección `http://` o falta `caCert` | Pon HTTPS y `caCert`. Solo en pruebas, `allowInsecure` |
| `clock_not_set` | ESP8266 o Pico sin la hora | `configTime(0, 0, "pool.ntp.org")` |
| `connection` | No conectó, se cortó o el certificado no corresponde | Prueba `curl --cacert raiz.pem ...` |
| `http` | El servidor respondió un error | Mira `httpStatus()`. Con 200, revisa que no use `chunked` |
| `timeout` | Dejaron de llegar datos | Red lenta: sube `stallTimeoutMs` |
| `bad_manifest` | No se entiende el manifiesto | ¿El servidor devolvió una página de error? |
| `manifest_too_big` | Pasa de `maxManifestBytes` | Retira versiones viejas |
| `bad_signature` | Ninguna llave del equipo lo firmó, o fue alterado | `sureota.py verify --public-key ...` |
| `size_mismatch`, `hash_mismatch` | El `.bin` del servidor no es el que se firmó | Súbelo otra vez; revisa la caché |
| `no_space` | No cabe | Revisa la tabla de particiones |
| `flash`, `activation` | No se pudo escribir o el arranque la rechazó | ¿Es para ese chip y tamaño de flash? |
| `storage` | No se pudo guardar el estado | ESP8266: LittleFS sin formatear. ESP32: partición `nvs` |
| `cancelled` | `cancelled()` devolvió `true` | — |

## Cuando no instala

| Texto | Qué significa |
|---|---|
| `up_to_date` | No hay nada mayor. ¿Subiste el número de versión? |
| `no_match` | Nada para ese producto, placa y canal. Deben ser idénticos |
| `not_in_rollout` | El porcentaje todavía no lo incluye |
| `version_blocked` | Falló 3 veces en ese equipo. Publica una versión mayor |
| `needs_newer_version` | Se firmó con `--min-from` y el equipo tiene una menor |
| `on_trial` | La versión actual no se ha confirmado |
| `reboot_pending` | Ya hay una instalada, esperando el reinicio |
| `busy` | `canInstall` devolvió `false`, o hay otra instalación en curso |

## Otros

**Se actualiza y a los 10 minutos regresa.** No se confirmó: no pudo leer el manifiesto o `healthy()` devolvió `false`. Ver [Prueba y regreso](REGRESO.md).

**Regresa siempre después de reiniciarlo yo.** Es lo esperado antes de confirmarse. Espera al evento `Confirmed`.

**La herramienta dice que el `.bin` «must have a single identity».** No usaste `SUREOTA_ID`, o firmas un `.bin` de otro proyecto.

**Dice que el `.bin` «does not contain» la llave.** Compilaste con otro `ota_key.h`, o la llave no está en `c.keys`.

**Arduino IDE dice «Falta ota_key.h».** Los ejemplos no traen llave: guarda el ejemplo en tu carpeta y crea la tuya. Ver [Arduino IDE](ARDUINO_IDE.md).

**Dice que es «the image of the whole flash».** Firmaste el `.merged.bin`. Firma el que termina en `.ino.bin`.

**El ESP8266 se reinicia durante la descarga HTTPS.** Suele ser falta de memoria. Mira `ESP.getFreeHeap()`; si tu servidor admite fragmentos TLS chicos (MFLN), baja `tlsRxBuffer`.
