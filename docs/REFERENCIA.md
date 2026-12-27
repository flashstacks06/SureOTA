# Referencia

## Opciones

| Opción | Predeterminado | Para qué |
|---|---|---|
| `identity`, `keys` | — | Obligatorias. Hasta 4 llaves públicas (ninguna con `allowUnsigned`) |
| `allowUnsigned` | no | Instala sin comprobar firmas. Ver [Seguridad](SEGURIDAD.md#sin-firma) |
| `minSignatures` | 1 | Cuántas llaves distintas deben haber firmado |
| `manifestUrl`, `caCert`, `headers` | — | Las cabeceras solo se mandan al servidor del manifiesto, nunca a otro |
| `allowInsecure` | no | Permite `http://` o no comprobar el certificado. La firma se exige igual salvo con `allowUnsigned` |
| `httpTimeoutMs`, `tlsRxBuffer` | 15 s, 16384 | El segundo, solo en ESP8266 |
| `channel` | `stable` | Canal que sigue el equipo |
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
| `beginUpload(tamaño, imagen)` | Como `beginWrite()`, sin manifiesto. Solo con `allowUnsigned`; rechaza el firmware de otro producto o placa |
| `installFrom(url, imagen)` | Descarga e instala una dirección suelta, con las mismas reglas |
| `queueInstall(url, imagen)`, `jobState()`, `jobError()` | Lo mismo en el siguiente `handle()`, y cómo va |
| `confirm()` | «Esta versión funciona» |
| `revert()` | Regresa a la anterior y reinicia. Solo mientras está a prueba |
| `reboot()` | Reinicia, para arrancar lo recién instalado |
| `forgetFailures()` | Vuelve a permitir una versión bloqueada |
| `package()`, `hasPackage()` | El paquete elegido: `version`, `notes`, `size`, `image`… |
| `onTrial()`, `rebootPending()`, `writing()`, `canRollback()` | Estado actual |
| `written()`, `total()`, `capacity()`, `httpStatus()` | Bytes escritos, tamaño, espacio disponible y último código HTTP |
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
| `Failed` | No se pudo revisar o instalar, o se canceló |
| `Confirmed` | La versión nueva pasó la prueba. En ESP8266, solo avisa que arrancó |
| `Reverted` | La versión nueva falló y se regresó a la anterior |

Cada `Installing` termina en un solo `Installed` o `Failed`, venga de donde venga. `Available` y `NoUpdate` solo se avisan desde `handle()`. Si llamas tú a `check()` o `install()` y fallan antes de `Installing`, solo lo dice lo que devuelven.

Los errores y su solución están en [Problemas comunes](PROBLEMAS.md).

## Panel (opcional)

`#include <SureOTAPanel.h>` y `SureOTAPanel panel(ota);`. Avisa a SureOTA Pro la versión y lo que pasó con las actualizaciones. Si el panel no responde, las actualizaciones siguen igual.

| Opción | Predeterminado | Para qué |
|---|---|---|
| `url`, `code` | — | Dirección del panel y código de registro del producto |
| `everyMs` | 5 min | Cada cuánto avisa. Mínimo 30 s |
| `caCert`, `allowInsecure`, `tlsRxBuffer` | — | Igual que en `SureOTAConfig` |
| `httpTimeoutMs` | 8 s | El aviso detiene `loop()` mientras se manda |

| Método | Qué hace |
|---|---|
| `begin(config)` | Siempre después de `ota.begin()` |
| `handle()` | En `loop()`, después de `ota.handle()` y solo con red |
| `now()` | Avisa en el siguiente `handle()` |
| `lastStatus()` | Último código HTTP. 0 = sin conexión; 403 = hay que permitir el registro de nuevo en el panel |

## Herramienta

| Orden | Qué hace |
|---|---|
| `new NOMBRE [--board esp32dev]` | Crea un proyecto completo de PlatformIO en la carpeta `NOMBRE`, listo para grabar. Si la llave ya existe, la reutiliza |
| `new NOMBRE --arduino` | Lo mismo, como sketch de Arduino IDE. Aquí `--board` solo es el nombre de tu placa en la identidad (`board-v1` si no lo pones) |
| `new NAME --unsigned` | Proyecto sin llaves ni firma |
| `send [ARCHIVO.bin]` | Dentro del proyecto: compila (PlatformIO), publica, firma si el firmware lleva tu llave y sirve en tu red. `--no-serve` solo publica |
| `create-key NOMBRE [--out archivo.h]` | Crea una llave en `~/.sureota` |
| `sign ARCHIVO --key NOMBRE` | Firma y agrega al manifiesto. `--channel`, `--rollout`, `--notes`, `--min-from`, `--url-base`, `--fs` |
| `rollout VERSION N` | Cambia a cuántos equipos les toca |
| `withdraw VERSION` | Deja de ofrecer una versión |
| `verify --public-key llave.pub.pem` | Comprueba firmas y archivos de la carpeta |
| `upload --panel URL` | Sube a SureOTA Pro lo que falte. `--version`, `--product`, `--hardware`, `--channel`. `SUREOTA_TOKEN` da el acceso sin preguntarlo |
| `serve [--lan]` | Servidor de prueba |

Todas menos `new` y `create-key` trabajan en la carpeta `publish/`; se cambia con `--dir`. `SUREOTA_KEYS` cambia la carpeta de llaves y `SUREOTA_PASSWORD` da la contraseña sin preguntarla (solo para pruebas automáticas).

Los nombres en español de la 0.1.0 (`firmar`, `--llave`, `SUREOTA_CLAVE`…) siguen funcionando.
