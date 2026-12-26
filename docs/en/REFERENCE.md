# Reference

## Options

| Option | Default | What it is for |
|---|---|---|
| `identity`, `keys` | — | Required. Up to 4 public keys |
| `minSignatures` | 1 | How many different keys must have signed |
| `manifestUrl`, `caCert`, `headers` | — | Headers are only sent to the manifest's server, never to another |
| `allowInsecure` | no | Allows `http://` or not checking the certificate. The signature is still required |
| `httpTimeoutMs`, `tlsRxBuffer` | 15 s, 16384 | The second one, ESP8266 only |
| `channel` | `estable` | Channel the device follows |
| `deviceId` | MAC | Used to decide the percentage |
| `checkEveryMs`, `firstCheckMs`, `jitterPercent` | 6 h, 15 s, 10% | When to check. 0 in the first one = only with `check()` |
| `autoInstall`, `autoReboot` | yes, yes | Turn them off to ask the user for permission |
| `allowDowngrade` | no | Accept signed earlier versions |
| `allowFilesystem` | no | Accept LittleFS/SPIFFS images |
| `downloadRetries`, `retryDelayMs`, `stallTimeoutMs` | 5, 2 s, 20 s | Tolerance to dropped connections |
| `trialMs`, `stableMs`, `maxAttempts`, `manualConfirm` | 10 min, 30 s, 3, no | Trial period |
| `maxManifestBytes` | 16384 (4096 on ESP8266) | About 700 bytes per published version |
| `healthy`, `canInstall`, `cancelled`, `feed`, `onProgress`, `onEvent` | — | Your functions. `feed` is for feeding the watchdog |

The `caCert` and key pointers must stay valid as long as you use `ota`: declare them as global constants.

## Methods

| Method | What it does |
|---|---|
| `begin(config)` | Checks the configuration and reads the state. Returns an `Error` |
| `handle()` | In `loop()`: trial period, checks, install and restart |
| `check()` | Downloads the manifest and picks a package, without installing |
| `offer(text, length, url)` | The same, with a manifest that arrived some other way. The URL is optional: it is the base for relative ones |
| `install()` | Downloads and installs the chosen package |
| `beginWrite()`, `write()`, `endWrite()`, `abortWrite()` | Install from bytes that arrive some other way, in order |
| `confirm()` | "This version works" |
| `revert()` | Goes back to the previous one and restarts. Only while on trial |
| `reboot()` | Restarts, to boot what was just installed |
| `forgetFailures()` | Allows a blocked version again |
| `package()`, `hasPackage()` | The chosen package: `version`, `notes`, `size`, `image`… |
| `onTrial()`, `rebootPending()`, `writing()`, `canRollback()` | Current state |
| `written()`, `httpStatus()` | Bytes written and last HTTP code |
| `version()`, `product()`, `hardware()`, `deviceId()` | This device's data |

With `beginWrite()`/`endWrite()`, `handle()` does the restart if `autoReboot` is on.

`handle()`, `check()` and `install()` **block** while downloading.

## Events

| `sureota::Event` | When |
|---|---|
| `Available` | There is a new version |
| `NoUpdate` | It checked and there is nothing to install; the error says why |
| `Installing` | It is about to write to flash |
| `Installed` | Written and verified |
| `Failed` | It could not check or install |
| `Confirmed` | The new version passed the trial. On ESP8266 it only means that it booted |
| `Reverted` | The new version failed and the device went back to the previous one |

`Available`, `NoUpdate`, `Installed` and `Failed` are only reported from `handle()`. If you call `check()` or `install()` yourself, use what they return.

Errors and how to fix them are in [Troubleshooting](TROUBLESHOOTING.md).

## Panel (optional, 0.2.0)

`#include <SureOTAPanel.h>` and `SureOTAPanel panel(ota);`. Reports the version and what happened with updates to SureOTA-Panel. If the panel does not answer, updates carry on as usual.

| Option | Default | What it is for |
|---|---|---|
| `url`, `code` | — | Panel address and the product's enrollment code |
| `everyMs` | 5 min | How often it reports. Minimum 30 s |
| `caCert`, `allowInsecure`, `tlsRxBuffer` | — | Same as in `SureOTAConfig` |
| `httpTimeoutMs` | 8 s | The report blocks `loop()` while it is sent |

| Method | What it does |
|---|---|
| `begin(config)` | Always after `ota.begin()` |
| `handle()` | In `loop()`, after `ota.handle()` and only when connected |
| `now()` | Report on the next `handle()` |
| `lastStatus()` | Last HTTP code. 0 = no connection; 403 = allow it to enroll again in the panel |

## Tool

`python3 tools/sureota.py COMMAND`. Commands and options are in Spanish:

| Command | What it does |
|---|---|
| `crear-llave NAME [--salida file.h]` | **Create key** in `~/.sureota`; `--salida` writes the C++ header |
| `firmar FILE --llave NAME` | **Sign** and add to the manifest |
| `porcentaje VERSION N` | **Percentage** of devices that get it |
| `retirar VERSION` | **Withdraw**: stop offering a version |
| `verificar --publica key.pub.pem` | **Verify** the folder's signatures and files |
| `subir --panel URL` | **Upload** what is missing to SureOTA-Panel (0.2.0). `--version`, `--producto`, `--hardware`, `--canal` |
| `servir [--red]` | **Serve** for testing; `--red` makes it visible on your network, `--puerto` sets the port |

| Option of `firmar` | Meaning |
|---|---|
| `--llave` | Key to sign with. Can be repeated |
| `--canal` | Channel |
| `--porcentaje` | Percentage of devices |
| `--notas` | Release notes |
| `--desde` | Minimum version the device must have |
| `--url-base` | Where the `.bin` files are, if not next to the manifest |
| `--archivos` | It is a file system image; needs `--producto`, `--hardware` and `--version` |
| `--llave-saliente` | The new `.bin` no longer trusts one of the signing keys |

All except `crear-llave` work on the `publicar/` folder; change it with `--publicar`. The environment variable `SUREOTA_LLAVES` changes the key folder, `SUREOTA_CLAVE` gives the password without asking (only for automated tests) and `SUREOTA_ACCESO` gives the panel token.
