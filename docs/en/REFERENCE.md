# Reference

## Options

| Option | Default | What it is for |
|---|---|---|
| `identity`, `keys` | — | Required. Up to 4 public keys (none with `allowUnsigned`) |
| `allowUnsigned` | no | Install without checking signatures. See [Security](SECURITY.md#without-signatures) |
| `minSignatures` | 1 | How many different keys must have signed |
| `manifestUrl`, `caCert`, `headers` | — | Headers are only sent to the manifest's server, never to another |
| `allowInsecure` | no | Allows `http://` or not checking the certificate. The signature is still required unless `allowUnsigned` |
| `httpTimeoutMs`, `tlsRxBuffer` | 15 s, 16384 | The second one, ESP8266 only |
| `channel` | `stable` | Channel the device follows |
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
| `beginUpload(size, image)` | Like `beginWrite()`, without a manifest. Only with `allowUnsigned`; rejects firmware for another product or board |
| `installFrom(url, image)` | Downloads and installs a loose address, under the same rules |
| `queueInstall(url, image)`, `jobState()`, `jobError()` | The same on the next `handle()`, and how it is going |
| `confirm()` | "This version works" |
| `revert()` | Goes back to the previous one and restarts. Only while on trial |
| `reboot()` | Restarts, to boot what was just installed |
| `forgetFailures()` | Allows a blocked version again |
| `package()`, `hasPackage()` | The chosen package: `version`, `notes`, `size`, `image`… |
| `onTrial()`, `rebootPending()`, `writing()`, `canRollback()` | Current state |
| `written()`, `total()`, `capacity()`, `httpStatus()` | Bytes written, size, available room and last HTTP code |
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
| `Failed` | It could not check or install, or it was cancelled |
| `Confirmed` | The new version passed the trial. On ESP8266 it only means that it booted |
| `Reverted` | The new version failed and the device went back to the previous one |

Each `Installing` ends in exactly one `Installed` or `Failed`, wherever it came from. `Available` and `NoUpdate` are only reported from `handle()`. If you call `check()` or `install()` yourself and they fail before `Installing`, only the return value says so.

Errors and how to fix them are in [Troubleshooting](TROUBLESHOOTING.md).

## Panel (optional, 0.2.0)

`#include <SureOTAPanel.h>` and `SureOTAPanel panel(ota);`. Reports the version and what happened with updates to SureOTA Pro. If the panel does not answer, updates carry on as usual.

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

`python3 tools/sureota.py COMMAND`. Add `--help` for the full list of options.

| Command | What it does |
|---|---|
| `new NAME [--board esp32dev]` | Creates a complete PlatformIO project in the folder `NAME`, ready to flash. Reuses the key if it exists |
| `new NAME --arduino` | The same, as an Arduino IDE sketch. Here `--board` is only the name of your board in the identity (`board-v1` if omitted) |
| `new NAME --unsigned` | Project with no keys and no signature |
| `send [FILE.bin]` | Inside the project: compiles (PlatformIO), publishes, signs if the firmware carries your key, and serves on your network. `--no-serve` only publishes |
| `create-key NAME [--out file.h]` | Creates a key in `~/.sureota`; `--out` writes the C++ header |
| `sign FILE --key NAME` | Signs and adds to the manifest |
| `rollout VERSION N` | Changes the percentage of devices that get it |
| `withdraw VERSION` | Stops offering a version |
| `verify --public-key key.pub.pem` | Checks the folder's signatures and files |
| `upload --panel URL` | Uploads what is missing to SureOTA Pro. `--version`, `--product`, `--hardware`, `--channel` |
| `serve [--lan]` | Test server; `--lan` makes it visible on your network, `--port` sets the port |

| Option of `sign` | Meaning |
|---|---|
| `--key` | Key to sign with. Can be repeated |
| `--channel` | Channel |
| `--rollout` | Percentage of devices |
| `--notes` | Release notes |
| `--min-from` | Minimum version the device must have |
| `--url-base` | Where the `.bin` files are, if not next to the manifest |
| `--fs` | It is a file system image; needs `--product`, `--hardware` and `--version` |
| `--unsigned` | Publish without a signature, instead of `--key` |
| `--outgoing-key` | The new `.bin` no longer trusts one of the signing keys |

All except `new` and `create-key` work on the `publish/` folder; change it with `--dir`. The environment variable `SUREOTA_KEYS` changes the key folder, `SUREOTA_PASSWORD` gives the password without asking (only for automated tests) and `SUREOTA_TOKEN` gives the panel token.

The Spanish names from 0.1.0 (`firmar`, `--llave`, `SUREOTA_CLAVE`…) still work.
