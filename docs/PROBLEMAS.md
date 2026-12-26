# Problemas comunes

Muestra el error con `sureota::errorText(e)`.

## Al iniciar o instalar

| Texto | Qué pasa | Qué hacer |
|---|---|---|
| `configuracion` | Identidad, llave o dirección mal puestas | Usa `SUREOTA_ID`, versión con tres números y una llave de `crear-llave` |
| `no_listo` | Falta `begin()` o no hay paquete elegido | Llama antes a `check()` u `offer()` |
| `conexion_insegura` | Dirección `http://` o falta `caCert` | Pon HTTPS y `caCert`. Solo en pruebas, `allowInsecure` |
| `sin_hora` | ESP8266 sin la hora | `configTime(0, 0, "pool.ntp.org")` |
| `conexion` | No conectó, se cortó o el certificado no corresponde | Prueba `curl --cacert raiz.pem ...` |
| `http` | El servidor respondió un error | Mira `httpStatus()`. Con 200, revisa que no use `chunked` |
| `tiempo_agotado` | Dejaron de llegar datos | Red lenta: sube `stallTimeoutMs` |
| `manifiesto_invalido` | No se entiende el manifiesto | ¿El servidor devolvió una página de error? |
| `manifiesto_grande` | Pasa de `maxManifestBytes` | Retira versiones viejas |
| `firma_invalida` | Ninguna llave del equipo lo firmó, o fue alterado | `sureota.py verificar --publica ...` |
| `tamano`, `huella` | El `.bin` del servidor no es el que se firmó | Súbelo otra vez; revisa la caché |
| `sin_espacio` | No cabe | Revisa la tabla de particiones |
| `flash`, `activacion` | No se pudo escribir o el arranque la rechazó | ¿Es para ese chip y tamaño de flash? |
| `guardado` | No se pudo guardar el estado | ESP8266: LittleFS sin formatear. ESP32: partición `nvs` |
| `cancelada` | `cancelled()` devolvió `true` | — |

## Cuando no instala

| Texto | Qué significa |
|---|---|
| `al_dia` | No hay nada mayor. ¿Subiste el número de versión? |
| `sin_paquete` | Nada para ese producto, placa y canal. Deben ser idénticos |
| `aun_no_toca` | El porcentaje todavía no lo incluye |
| `version_bloqueada` | Falló 3 veces en ese equipo. Publica una versión mayor |
| `falta_version_intermedia` | Se firmó con `--desde` y el equipo tiene una menor |
| `a_prueba` | La versión actual no se ha confirmado |
| `falta_reiniciar` | Ya hay una instalada, esperando el reinicio |
| `ocupado` | `canInstall` devolvió `false`, o hay otra instalación en curso |

## Otros

**Se actualiza y a los 10 minutos regresa.** No se confirmó: no pudo leer el manifiesto o `healthy()` devolvió `false`. Ver [Prueba y regreso](REGRESO.md).

**Regresa siempre después de reiniciarlo yo.** Es lo esperado antes de confirmarse. Espera al evento `Confirmed`.

**La herramienta dice que el `.bin` «debe tener una sola identidad».** No usaste `SUREOTA_ID`, o firmas un `.bin` de otro proyecto.

**Dice que el `.bin` «no lleva dentro» la llave.** Compilaste con otro `ota_llave.h`, o la llave no está en `c.keys`.

**El ESP8266 se reinicia durante la descarga HTTPS.** Suele ser falta de memoria. Mira `ESP.getFreeHeap()`; si tu servidor admite fragmentos TLS chicos (MFLN), baja `tlsRxBuffer`.
