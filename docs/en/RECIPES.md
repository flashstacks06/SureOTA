# Recipes

## Ask the user for permission

```cpp
c.autoInstall = false;
c.onEvent = [](sureota::Event e, sureota::Error) {
  if (e == sureota::Event::Available) showNotice(ota.package().version, ota.package().notes);
};
// when they accept:
sureota::Error e = ota.install();  // handle() restarts
```

## Do not interrupt work

```cpp
c.canInstall = [] { return !motorRunning && !customerPresent; };
```

It is checked before installing, restarting and going back to the previous version.

## With a watchdog

An HTTPS connection can take tens of seconds. Give it at least 60 s and feed it:

```cpp
c.feed = [] { esp_task_wdt_reset(); };
```

## From an SD card

Copy `manifest.json` and the signed `.bin` as `firmware.bin`:

```cpp
sureota::Error installFrom(fs::FS& fs) {
  File m = fs.open("/manifest.json"), b = fs.open("/firmware.bin");
  if (!m || !b) return sureota::Error::NotReady;
  String text = m.readString();
  sureota::Error e = ota.offer(text.c_str(), text.length());
  if (e == sureota::Error::Ok) e = ota.beginWrite();
  if (e != sureota::Error::Ok) return e;
  static uint8_t chunk[1024];
  while (b.available()) {
    size_t n = b.read(chunk, sizeof chunk);
    if (!n) break;
    e = ota.write(chunk, n);
    if (e != sureota::Error::Ok) return e;
  }
  return ota.endWrite();
}
```

The manifest must offer only that version.

## Over MQTT or BLE

The path is the same: the manifest to `offer()`, then `beginWrite()`, the chunks **in order** to `write()`, and finally `endWrite()`. If the connection is lost, call `abortWrite()`.

- **MQTT:** the simplest way is to send only the manifest over MQTT, signing with `--url-base https://...`, and call `install()` to fetch the `.bin` over HTTPS. Do not do it inside your library's callback: store the message and process it in `loop()`.
- **BLE:** acknowledge each chunk before sending the next. SureOTA does not reorder.

Without `manifestUrl`, define `healthy()` or call `confirm()`: otherwise the new version is rolled back.

## Local portal

[`PortalLocal`](../../examples/PortalLocal/PortalLocal.ino) serves a page on the device itself for uploading the two files. The signature is required all the same.

| Properly signed | Altered or signed with another key |
|---|---|
| ![Portal in Spanish: "Installed. The device is restarting."](../img/portal-instalada.png) | ![Portal in Spanish: "Not installed: firma_invalida"](../img/portal-rechazada.png) |

*This is the example's page (in Spanish) opened on a computer, with simulated responses; it is not a capture from a board.*

It runs over `http://`, so the password travels unencrypted: use it only on networks you trust.

## Rotate keys

1. Create the new key and publish a version signed with the **old** one that trusts both: `c.keys = {OLD, NEW};`
2. Wait until **all** devices have it.
3. Sign the following versions with the new key and remove the old one from `c.keys`.

Devices that skip step 1 can only be updated by cable. If you cannot wait, publish the version that trusts only the new key with both signatures:

```bash
python3 tools/sureota.py firmar firmware.bin --llave old --llave new --llave-saliente
```

## Require two signatures

So that a single person cannot publish:

```cpp
c.keys = {ANA_KEY, LUIS_KEY};
c.minSignatures = 2;
```

`firmar` needs both keys on the same computer: `--llave ana --llave luis`.

## File system images (LittleFS or SPIFFS)

> They are written over the current files: **there is no backup and no rollback**. An interruption halfway leaves them damaged until the next install.

```cpp
c.allowFilesystem = true;
c.onEvent = [](sureota::Event e, sureota::Error) {
  if (e == sureota::Event::Installing && ota.package().image == sureota::Image::Filesystem) LittleFS.end();
};
```

```bash
pio run -t buildfs
python3 tools/sureota.py firmar .pio/build/my_board/littlefs.bin --archivos \
  --producto my-product --hardware board-v1 --version 1.0.0 --llave my-product
```

They have their own version. Use `--desde` if they need a certain firmware. Mount them again when it finishes.
