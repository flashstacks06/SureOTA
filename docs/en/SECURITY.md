# Security

It protects against someone who controls your server, your network or your domain: without the private key they cannot install anything. It does **not** protect against:

- Someone who steals your private key and its password.
- Someone who has the device in hand and flashes it over USB. That is what the ESP32's Secure Boot and flash encryption are for; SureOTA does not enable them.
- Someone who controls the server and decides *not* to offer a version, or changes the percentage or the address, which are not signed.

## Good habits

- One key per product. A long password and a backup outside your computer.
- Never upload the private key to the repository, the server or a CI service.
- Use HTTPS with `caCert`. Without it the signature still protects you, but anyone on the network sees which version you download and the headers you send.
- `allowDowngrade` lets an old version with known flaws be reinstalled. Leave it off in production.
- The `.bin` is **not encrypted**: whoever downloads it can read it. Do not put passwords or service keys in it.

## Reporting a vulnerability

Do not open a public issue with the details. Use **Security → Report a vulnerability** on GitHub if available, or open an issue that only asks for a private contact.

## Without signatures

`c.allowUnsigned = true` (with no `keys`), `new --unsigned` and `sign --unsigned` turn the signature check off. It is off unless you ask for it.

Without signatures, whoever controls the server, or the network if you use `http://`, **can install any firmware** on your devices. The SHA-256 then only detects corrupted downloads. Use it for learning and testing on your own network; if you must use it elsewhere, use HTTPS with `caCert`.

To move to signatures: create a key, put it in `c.keys`, remove `allowUnsigned` and publish that version with `sign --key`. Devices without keys install it, and from then on require a signature. ESP8266 cannot roll back, so try it on one board first.

## Portal on the device

`SureOTAPortal` uses HTTP: on someone else's network the password can be seen. Without signatures, whoever has it can install any firmware; with keys, the signature is still required. Installing from an address, writing files and access without a password are off by default.
