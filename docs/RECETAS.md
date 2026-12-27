# Recetas

## Pedir permiso al usuario

```cpp
c.autoInstall = false;
c.onEvent = [](sureota::Event e, sureota::Error) {
  if (e == sureota::Event::Available) mostrarAviso(ota.package().version, ota.package().notes);
};
// cuando acepte:
sureota::Error e = ota.install();  // handle() reinicia
```

## No interrumpir el trabajo

```cpp
c.canInstall = [] { return !motorEncendido && !hayCliente; };
```

Se consulta antes de instalar, de reiniciar y de regresar a la versión anterior.

## Con watchdog

Una conexión HTTPS puede tardar decenas de segundos. Dale al menos 60 s y aliméntalo:

```cpp
c.feed = [] { esp_task_wdt_reset(); };
```

## Desde una tarjeta SD

Copia `manifest.json` y el `.bin` firmado como `firmware.bin`:

```cpp
sureota::Error instalarDesde(fs::FS& fs) {
  File m = fs.open("/manifest.json"), b = fs.open("/firmware.bin");
  if (!m || !b) return sureota::Error::NotReady;
  String texto = m.readString();
  sureota::Error e = ota.offer(texto.c_str(), texto.length());
  if (e == sureota::Error::Ok) e = ota.beginWrite();
  if (e != sureota::Error::Ok) return e;
  static uint8_t trozo[1024];
  while (b.available()) {
    size_t n = b.read(trozo, sizeof trozo);
    if (!n) break;
    e = ota.write(trozo, n);
    if (e != sureota::Error::Ok) return e;
  }
  return ota.endWrite();
}
```

El manifiesto debe ofrecer solo esa versión.

## Por MQTT o BLE

Es el mismo recorrido: manifiesto a `offer()`, luego `beginWrite()`, los trozos **en orden** a `write()` y al final `endWrite()`. Si se pierde la conexión, llama a `abortWrite()`.

- **MQTT:** lo más sencillo es mandar solo el manifiesto por MQTT, con `--url-base https://...` al firmar, y llamar a `install()` para bajar el `.bin` por HTTPS. No lo hagas dentro del aviso de tu librería: guarda el mensaje y procésalo en `loop()`.
- **BLE:** confirma cada trozo antes de mandar el siguiente. SureOTA no reordena.

Sin `manifestUrl`, define `healthy()` o llama a `confirm()`: si no, la versión nueva se regresa.

## Portal local

`SureOTAPortal` pone en el equipo una página en `/update` para subir el firmware desde el navegador:

```cpp
#include <SureOTAPortal.h>
SureOTAWebServer web(80);
SureOTAPortal portal(ota);
// En setup(), después de ota.begin():
if (portal.begin(web, "admin", PASSWORD)) web.begin();
// En loop():
web.handleClient();
ota.handle();
```

Con `allowUnsigned` basta el `.bin`; con llaves pide también `manifest.json`. Usa HTTP: solo en redes de confianza. Todo lo siguiente es opcional y viene apagado:

| Opción | Qué hace |
|---|---|
| `setTitle("Riego")`, `setAccent("#0f766e")` | Título y color propios |
| `setUrlMode(true)` | Instalar desde una dirección, sin manifiesto. Solo sin firma; necesita `c.caCert`, o `c.allowInsecure` para `http://` |
| `setFilesystemMode(true)` | Imágenes LittleFS/SPIFFS. Necesita `c.allowFilesystem`. **Borra los archivos del equipo, sin respaldo**. En ESP8266 borra también el estado de SureOTA |
| `setEnabled(false)` | Apaga el portal; se puede cambiar en cualquier momento |
| `allowNoPassword = true` | Antes de `begin()`. Cualquiera en la red puede instalar |

Ejemplo: [`LocalPortal`](../examples/LocalPortal/LocalPortal.ino).

### Con ESPAsyncWebServer

`SureOTAAsyncPortal` ofrece lo mismo sobre `ESP32Async/ESPAsyncWebServer`, solo en ESP32. Esa librería se instala aparte (LGPL-3.0). En `loop()` llama a `portal.handle()` **en lugar de** `ota.handle()`. Durante una subida, `onEvent` y `onProgress` corren en la tarea del servidor: que sean cortos. Todavía no se puede combinar con `SureOTAPanel`. Ejemplo: [`AsyncPortal`](../examples/AsyncPortal/AsyncPortal.ino).

| Bien firmada | Alterada o de otra llave |
|---|---|
| ![Portal: «Instalada. El equipo se reinicia.»](img/portal-instalada.png) | ![Portal: «No se instaló: bad_signature»](img/portal-rechazada.png) |

*Es la página del ejemplo abierta en una computadora, con respuestas simuladas; no es una captura desde una placa.*

Va por `http://`, así que la contraseña viaja sin cifrar: úsalo solo en redes de confianza.

## Cambiar de llave

1. Crea la nueva y publica una versión firmada con la **vieja** que confíe en las dos: `c.keys = {VIEJA, NUEVA};`
2. Espera a que **todos** los equipos la tengan.
3. Firma las siguientes con la nueva y quita la vieja de `c.keys`.

Los equipos que se salten el paso 1 solo se podrán actualizar por cable. Si no puedes esperar, publica la versión que solo confía en la nueva con las dos firmas:

```bash
python3 tools/sureota.py sign firmware.bin --key vieja --key nueva --outgoing-key
```

## Exigir dos firmas

Para que una sola persona no pueda publicar:

```cpp
c.keys = {LLAVE_ANA, LLAVE_LUIS};
c.minSignatures = 2;
```

`sign` necesita las dos llaves en la misma computadora: `--key ana --key luis`.

## Archivos (LittleFS o SPIFFS)

> Se escriben encima de los actuales: **no hay respaldo ni regreso**. Un corte a la mitad los deja dañados hasta la siguiente instalación.

```cpp
c.allowFilesystem = true;
c.onEvent = [](sureota::Event e, sureota::Error) {
  if (e == sureota::Event::Installing && ota.package().image == sureota::Image::Filesystem) LittleFS.end();
};
```

```bash
pio run -t buildfs
python3 tools/sureota.py sign .pio/build/mi_placa/littlefs.bin --fs \
  --product mi-producto --hardware placa-v1 --version 1.0.0 --key mi-producto
```

Llevan su propia versión. Usa `--min-from` si necesitan cierto firmware. Vuelve a montarlos al terminar.
