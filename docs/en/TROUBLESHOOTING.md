# Troubleshooting

Print the error with `sureota::errorText(e)`.

## When starting or installing

| Text | What happens | What to do |
|---|---|---|
| `bad_config` | Wrong identity, key or address | Use `SUREOTA_ID`, a version with three numbers and a key from `create-key` |
| `not_ready` | `begin()` is missing or no package is chosen | Call `check()` or `offer()` first |
| `insecure_connection` | `http://` address or missing `caCert` | Use HTTPS and `caCert`. For testing only, `allowInsecure` |
| `clock_not_set` | ESP8266 or Pico without the time | `configTime(0, 0, "pool.ntp.org")` |
| `connection` | It did not connect, it dropped, or the certificate does not match | Try `curl --cacert root.pem ...` |
| `http` | The server answered with an error | Look at `httpStatus()`. If it is 200, check that it does not use `chunked` |
| `timeout` | Data stopped arriving | Slow network: raise `stallTimeoutMs` |
| `bad_manifest` | The manifest cannot be understood | Did the server return an error page? |
| `manifest_too_big` | Exceeds `maxManifestBytes` | Withdraw old versions |
| `bad_signature` | None of the device's keys signed it, or it was altered | `sureota.py verify --public-key ...` |
| `size_mismatch`, `hash_mismatch` | The server's `.bin` is not the one that was signed | Upload it again; check the cache |
| `no_space` | It does not fit | Check the partition table |
| `flash`, `activation` | It could not be written, or the bootloader rejected it | Is it for that chip and flash size? |
| `storage` | The state could not be saved | ESP8266: LittleFS not formatted. ESP32: `nvs` partition |
| `cancelled` | `cancelled()` returned `true` | — |

## When it does not install

| Text | What it means |
|---|---|
| `up_to_date` | Nothing higher. Did you raise the version number? |
| `no_match` | Nothing for that product, board and channel. They must match exactly |
| `not_in_rollout` | The percentage does not include it yet |
| `version_blocked` | It failed 3 times on that device. Publish a higher version |
| `needs_newer_version` | It was signed with `--min-from` and the device has a lower one |
| `on_trial` | The current version has not been confirmed |
| `reboot_pending` | One is already installed, waiting for the restart |
| `busy` | `canInstall` returned `false`, or another install is in progress |

## Others

**It updates and goes back after 10 minutes.** It was not confirmed: it could not read the manifest or `healthy()` returned `false`. See [Trial and rollback](ROLLBACK.md).

**It always goes back after I restart it.** That is expected before it is confirmed. Wait for the `Confirmed` event.

**The tool says the `.bin` "must have a single identity".** You did not use `SUREOTA_ID`, or you are signing a `.bin` from another project.

**It says the `.bin` "does not contain" the key.** You compiled with a different key header, or the key is not in `c.keys`.

**The Arduino IDE says "Falta ota_key.h" (missing).** The examples do not include a key: save the example in your own folder and create yours. See [Arduino IDE](ARDUINO_IDE.md).

**It says it is "the image of the whole flash".** You signed the `.merged.bin`. Sign the one that ends in `.ino.bin`.

**The ESP8266 restarts during the HTTPS download.** Usually it is out of memory. Look at `ESP.getFreeHeap()`; if your server supports small TLS fragments (MFLN), lower `tlsRxBuffer`.
