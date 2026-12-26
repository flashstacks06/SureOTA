# Referencia

## Opciones

| Opción | Predeterminado | Para qué |
|---|---|---|
| `identity`, `keys` | — | Obligatorias. Hasta 4 llaves públicas |
| `minSignatures` | 1 | Cuántas llaves distintas deben haber firmado |
| `manifestUrl`, `caCert`, `headers` | — | Las cabeceras solo se mandan al servidor del manifiesto, nunca a otro |
| `allowInsecure` | no | Permite `http://` o no comprobar el certificado. La firma se exige igual |
| `httpTimeoutMs`, `tlsRxBuffer` | 15 s, 16384 | El segundo, solo en ESP8266 |
| `channel` | `estable` | Canal que sigue el equipo |
| `deviceId` | MAC | Con él se reparte el porcentaje |
| `checkEveryMs`, `firstCheckMs`, `jitterPercent` | 6 h, 15 s, 10 % | Cuándo revisar. 0 en el primero = solo con `check()` |
| `autoInstall`, `autoReboot` | sí, sí | Apágalas para pedir permiso al usuario |
| `allowDowngrade` | no | Aceptar versiones anteriores firmadas |
| `allowFilesystem` | no | Aceptar imágenes de LittleFS/SPIFFS |
| `downloadRetries`, `retryDelayMs`, `stallTimeoutMs` | 5, 2 s, 20 s | Tolerancia a cortes |
| `trialMs`, `stableMs`, `maxAttempts`, `manualConfirm` | 10 min, 30 s, 3, no | Periodo de prueba |
| `maxManifestBytes` | 16384 (4096 en ESP8266) | Unos 700 bytes por versión publicada |
| `healthy`, `canInstall`, `cancelled`, `feed`, `onProgress`, `onEvent` | — | Funciones tuyas. `feed` es para alimentar el watchdog |

Las direcciones de `caCert` y de las llaves deben seguir existiendo mientras uses `ota`: decláralas como constantes globales.

## Métodos

| Método | Qué hace |
|---|---|
| `begin(config)` | Comprueba la configuración y lee el estado. Devuelve un `Error` |
| `handle()` | En `loop()`: periodo de prueba, revisiones, instalación y reinicio |
| `check()` | Descarga el manifiesto y elige un paquete, sin instalar |
| `offer(texto, largo, direccion)` | Igual, con un manifiesto que llegó por otro medio. La dirección es opcional: sirve de base para las relativas |
| `install()` | Descarga e instala el paquete elegido |
| `beginWrite()`, `write()`, `endWrite()`, `abortWrite()` | Instala con bytes que llegan por otro medio, en orden |
| `confirm()` | «Esta versión funciona» |
| `revert()` | Regresa a la anterior y reinicia. Solo mientras está a prueba |
| `reboot()` | Reinicia, para arrancar lo recién instalado |
| `forgetFailures()` | Vuelve a permitir una versión bloqueada |
| `package()`, `hasPackage()` | El paquete elegido: `version`, `notes`, `size`, `image`… |
| `onTrial()`, `rebootPending()`, `writing()`, `canRollback()` | Estado actual |
| `written()`, `httpStatus()` | Bytes escritos y último código HTTP |
| `version()`, `product()`, `hardware()`, `deviceId()` | Datos de este equipo |

Con `beginWrite()`/`endWrite()`, el reinicio lo hace `handle()` si `autoReboot` está activo.

`handle()`, `check()` e `install()` **bloquean** mientras descargan.

## Eventos

| `sureota::Event` | Cuándo |
|---|---|
| `Available` | Hay versión nueva |
| `NoUpdate` | Se revisó y no toca instalar; el error dice por qué |
| `Installing` | Va a empezar a escribir la flash |
| `Installed` | Escrita y comprobada |
| `Failed` | No se pudo revisar o instalar |
| `Confirmed` | La versión nueva pasó la prueba. En ESP8266, solo avisa que arrancó |
| `Reverted` | La versión nueva falló y se regresó a la anterior |

`Available`, `NoUpdate`, `Installed` y `Failed` solo se avisan desde `handle()`. Si llamas tú a `check()` o `install()`, usa lo que devuelven.

Los errores y su solución están en [Problemas comunes](PROBLEMAS.md).

## Herramienta

| Orden | Qué hace |
|---|---|
| `crear-llave NOMBRE [--salida archivo.h]` | Crea una llave en `~/.sureota` |
| `firmar ARCHIVO --llave NOMBRE` | Firma y agrega al manifiesto. `--canal`, `--porcentaje`, `--notas`, `--desde`, `--url-base`, `--archivos` |
| `porcentaje VERSION N` | Cambia a cuántos equipos les toca |
| `retirar VERSION` | Deja de ofrecer una versión |
| `verificar --publica llave.pub.pem` | Comprueba firmas y archivos de la carpeta |
| `servir [--red]` | Servidor de prueba |

Todas menos `crear-llave` trabajan en la carpeta `publicar/`; se cambia con `--publicar`. `SUREOTA_LLAVES` cambia la carpeta de llaves y `SUREOTA_CLAVE` da la contraseña sin preguntarla (solo para pruebas automáticas).
