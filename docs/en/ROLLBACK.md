# Trial and automatic rollback

![The new version is confirmed after working for 30 seconds in a row; if it fails, the device goes back, and the third failure blocks that version](img/prueba.svg)

ESP32 only. On ESP8266 `canRollback()` returns `false` and the new version is installed for good from the first boot.

## How it decides whether the new version works (ESP32)

It is confirmed when, for `stableMs` in a row (30 s):

1. it could download the manifest and find in it a valid signature for this device, meaning it **can still receive another update**; and
2. `healthy()` returns `true`, if you defined it. Put there whatever "it works" means for your product.

If it does not manage this within `trialMs` (10 min), it goes back. It also goes back on **any restart before being confirmed**, including a power cut; in that case it tries again, up to `maxAttempts`.

- If your server is down right after updating, the devices will go back. Raise `trialMs` if that can happen to you.
- Without `manifestUrl` and `healthy`, or with `manualConfirm`, you have to call `confirm()`.
- If `loop()` hangs, a separate timer restarts the device at twice `trialMs`. That last resort does not wait for `canInstall`.
- While on trial it accepts no other update: it would overwrite the backup.

## What you see on the device

[Emulator](../../test/qemu/probar.py) output, translated, when power is lost before the new version is confirmed:

```text
BOOT 1.0.0 trial=0 start=ok
OFFER ok
INSTALL ok
BOOT 1.1.0 trial=1 start=ok
(power cut)
BOOT 1.0.0 trial=0 start=ok
REVERTED
OFFER ok
INSTALL ok
BOOT 1.1.0 trial=1 start=ok
CONFIRMED
```

## Blocked versions

After `maxAttempts` failures (3), the device rejects that version **and every version before it** with `version_bloqueada`. Publish the fix with a higher number. To allow it again on one device, call `forgetFailures()`.

## What to put in `healthy()`

Something that fails if the new version is broken, and that does not depend on a customer or on luck:

```cpp
c.healthy = [] { return WiFi.status() == WL_CONNECTED && sensor.responds() && display.ready(); };
```

It is called on every `handle()` while on trial, so it must return quickly.
