# Troubleshooting

Print the error with `sureota::errorText(e)`. The texts are in Spanish; here is what each one means.

## When starting or installing

| Text | What happens | What to do |
|---|---|---|
| `configuracion` (configuration) | Wrong identity, key or address | Use `SUREOTA_ID`, a version with three numbers and a key from `crear-llave` |
| `no_listo` (not ready) | `begin()` is missing or no package is chosen | Call `check()` or `offer()` first |
| `conexion_insegura` (insecure connection) | `http://` address or missing `caCert` | Use HTTPS and `caCert`. For testing only, `allowInsecure` |
| `sin_hora` (no time) | ESP8266 without the time | `configTime(0, 0, "pool.ntp.org")` |
| `conexion` (connection) | It did not connect, it dropped, or the certificate does not match | Try `curl --cacert root.pem ...` |
| `http` | The server answered with an error | Look at `httpStatus()`. If it is 200, check that it does not use `chunked` |
| `tiempo_agotado` (timeout) | Data stopped arriving | Slow network: raise `stallTimeoutMs` |
| `manifiesto_invalido` (invalid manifest) | The manifest cannot be understood | Did the server return an error page? |
| `manifiesto_grande` (manifest too large) | Exceeds `maxManifestBytes` | Withdraw old versions |
| `firma_invalida` (invalid signature) | None of the device's keys signed it, or it was altered | `sureota.py verificar --publica ...` |
| `tamano` (size), `huella` (hash) | The server's `.bin` is not the one that was signed | Upload it again; check the cache |
| `sin_espacio` (no space) | It does not fit | Check the partition table |
| `flash`, `activacion` (activation) | It could not be written, or the bootloader rejected it | Is it for that chip and flash size? |
| `guardado` (save) | The state could not be saved | ESP8266: LittleFS not formatted. ESP32: `nvs` partition |
| `cancelada` (cancelled) | `cancelled()` returned `true` | — |

## When it does not install

| Text | What it means |
|---|---|
| `al_dia` (up to date) | Nothing higher. Did you raise the version number? |
| `sin_paquete` (no package) | Nothing for that product, board and channel. They must match exactly |
| `aun_no_toca` (not its turn yet) | The percentage does not include it yet |
| `version_bloqueada` (version blocked) | It failed 3 times on that device. Publish a higher version |
| `falta_version_intermedia` (intermediate version missing) | It was signed with `--desde` and the device has a lower one |
| `a_prueba` (on trial) | The current version has not been confirmed |
| `falta_reiniciar` (restart pending) | One is already installed, waiting for the restart |
| `ocupado` (busy) | `canInstall` returned `false`, or another install is in progress |

## Others

**It updates and goes back after 10 minutes.** It was not confirmed: it could not read the manifest or `healthy()` returned `false`. See [Trial and rollback](ROLLBACK.md).

**It always goes back after I restart it.** That is expected before it is confirmed. Wait for the `Confirmed` event.

**The tool says the `.bin` "debe tener una sola identidad"** (must have a single identity). You did not use `SUREOTA_ID`, or you are signing a `.bin` from another project.

**It says the `.bin` "no lleva dentro" the key** (does not contain it). You compiled with a different key header, or the key is not in `c.keys`.

**The ESP8266 restarts during the HTTPS download.** Usually it is out of memory. Look at `ESP.getFreeHeap()`; if your server supports small TLS fragments (MFLN), lower `tlsRxBuffer`.
