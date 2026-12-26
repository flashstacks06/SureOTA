# Publishing

`firmar` (sign) prepares the `publicar/` folder with the `.bin` files and `manifest.json`. Upload it to any file server. **The `.bin` files first and the manifest last**: otherwise a device could see the version before the file exists.

## Where

The server must send `Content-Length` (no `Transfer-Encoding: chunked`). To resume downloads it must also accept `Range`; if it does not, everything still works, but the device downloads again what it already had. Check it:

```bash
curl --http1.0 -s -o /dev/null -D - -r 100- https://example.com/ota/file.bin
```

It should answer `206` with `Content-Range`.

| Place | Notes |
|---|---|
| Your server (nginx, Caddy…) | A static folder is enough |
| GitHub Pages | The files are public. Use the final address, without redirects |
| GitHub Releases | `https://github.com/USER/REPO/releases/latest/download/manifest.json`. It redirects to another domain, so `caCert` needs the root of both |

With that same `curl` command, GitHub's servers answered correctly in December 2026. They have not been tested from a board.

## The root certificate

`caCert` is the certificate of the authority that signed your server's certificate, in PEM format. For Let's Encrypt, they are at [letsencrypt.org/certificates](https://letsencrypt.org/certificates/). Check that it is the right one before flashing it:

```bash
curl --cacert root.pem https://example.com/ota/manifest.json
```

```cpp
static const char ROOT[] = R"PEM(
-----BEGIN CERTIFICATE-----
...
-----END CERTIFICATE-----
)PEM";
```

You can put several one after another. Include a spare: if your server changes authority and the device does not know the new one, it will no longer be able to download anything.

## With SureOTA-Panel

SureOTA-Panel is a separate server, with user and password, that stores the versions and shows which boards are online. Instead of copying the folder (requires 0.2.0):

```bash
python3 tools/sureota.py subir --panel https://panel.example.com
```

It asks for a terminal access token, created in the panel's account section. After that, the percentage is changed in the panel, not in your folder. On the board, use the `ConPanel` example.

## Little by little

```bash
python3 tools/sureota.py firmar firmware.bin --llave my-product --porcentaje 5
python3 tools/sureota.py porcentaje 1.1.0 25
python3 tools/sureota.py porcentaje 1.1.0 100
```

Upload `manifest.json` after each change. When you raise the percentage, the devices already included stay included. Each version reaches different devices first.

## If something goes wrong

```bash
python3 tools/sureota.py porcentaje 1.1.0 0    # stop; it can be resumed
python3 tools/sureota.py retirar 1.1.0         # withdraw: no longer offered
```

**Stop first.** A device trying out the version needs to find a package signed for it in the manifest. At 0% it still finds it; if you withdraw the only one there was, it returns to the previous version.

Devices that already confirmed it keep it. To fix them, publish a **higher** version, even if it is the old code with a new number.

## Channels, boards and intermediate versions

- **Channels:** sign with `--canal beta` and set `c.channel = "beta"` on your test devices. The default channel is `estable` (stable).
- **Several boards:** compile each one with its own name in `SUREOTA_ID` and sign them all into the same folder. Each device takes its own.
- **Intermediate version:** `--desde 1.5.0` offers it only to devices on 1.5.0 or later. The others first go through another version that does apply to them, so do not withdraw that one.

The manifest holds about 20 versions on ESP32 and 5 on ESP8266. Withdraw the ones you no longer need.
