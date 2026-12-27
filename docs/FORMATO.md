# Formato del manifiesto (versión 1)

```json
{
  "sureota": 1,
  "packages": [
    {
      "payload": "<base64 de los datos firmados>",
      "signatures": ["<base64 de una firma DER>"],
      "url": "mi-producto-placa-v1-stable-firmware-1.1.0.bin",
      "rollout": 100
    }
  ]
}
```

`payload` es este JSON, en base64 estándar:

```json
{"v":1, "product":"mi-producto", "hardware":"placa-v1", "channel":"stable", "version":"1.1.0",
 "image":"firmware", "size":912345, "sha256":"<64 hex en minúsculas>", "min_from":"1.0.0", "notes":"..."}
```

- **Firma:** ECDSA P-256 con SHA-256 sobre `sureota-v1\n` seguido de los **bytes exactos** de los datos decodificados. No se vuelve a armar el JSON, así que el orden y los espacios no importan.
- `product`, `hardware` y `channel`: de 1 a 32 letras, números, `.`, `_` o `-`.
- `version` y `min_from`: `N.N.N`, hasta 5 dígitos cada número. `min_from` y `notes` (hasta 500 bytes) son opcionales.
- `image`: `firmware` o `filesystem`.
- `url`: completa o relativa al manifiesto.
- `rollout`: de 0 a 100; si falta, 100. A cada equipo le toca el número `SHA-256(sha256 + "|" + deviceId)`, primeros 4 bytes, módulo 100; instala si es menor que `rollout`.
- `url` y `rollout` **no están firmados**, para poder cambiarlos sin la llave.
- El equipo ignora los paquetes que no entiende o no están bien firmados, y elige la versión más alta que le corresponda. El firmware va antes que los archivos.
- Se leen hasta 4 firmas por paquete. Las versiones sin firma llevan la lista vacía y solo se aceptan con `allowUnsigned`.
