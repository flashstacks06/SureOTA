# Manifest format (version 1)

```json
{
  "sureota": 1,
  "packages": [
    {
      "payload": "<base64 of the signed data>",
      "signatures": ["<base64 of a DER signature>"],
      "url": "my-product-board-v1-stable-firmware-1.1.0.bin",
      "rollout": 100
    }
  ]
}
```

`payload` is this JSON, in standard base64:

```json
{"v":1, "product":"my-product", "hardware":"board-v1", "channel":"stable", "version":"1.1.0",
 "image":"firmware", "size":912345, "sha256":"<64 lowercase hex>", "min_from":"1.0.0", "notes":"..."}
```

- **Signature:** ECDSA P-256 with SHA-256 over `sureota-v1\n` followed by the **exact bytes** of the decoded data. The JSON is never rebuilt, so order and spaces do not matter.
- `product`, `hardware` and `channel`: 1 to 32 letters, digits, `.`, `_` or `-`.
- `version` and `min_from`: `N.N.N`, up to 5 digits per number. `min_from` and `notes` (up to 500 bytes) are optional.
- `image`: `firmware` or `filesystem`.
- `url`: absolute or relative to the manifest.
- `rollout`: 0 to 100; 100 if missing. Each device gets the number `SHA-256(sha256 + "|" + deviceId)`, first 4 bytes, modulo 100; it installs if that is lower than `rollout`.
- `url` and `rollout` are **not signed**, so they can be changed without the key.
- The device ignores packages it does not understand or that are not properly signed, and picks the highest version that applies to it. Firmware goes before files.
- Up to 4 signatures are read per package. Unsigned versions have an empty list and are only accepted with `allowUnsigned`.
