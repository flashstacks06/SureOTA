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

[`PortalLocal`](../examples/PortalLocal/PortalLocal.ino) muestra una página en el propio equipo para subir los dos archivos. La firma se exige igual.

| Bien firmada | Alterada o de otra llave |
|---|---|
| ![Portal: «Instalada. El equipo se reinicia.»](img/portal-instalada.png) | ![Portal: «No se instaló: firma_invalida»](img/portal-rechazada.png) |

*Es la página del ejemplo abierta en una computadora, con respuestas simuladas; no es una captura desde una placa.*

Va por `http://`, así que la contraseña viaja sin cifrar: úsalo solo en redes de confianza.

## Cambiar de llave

1. Crea la nueva y publica una versión firmada con la **vieja** que confíe en las dos: `c.keys = {VIEJA, NUEVA};`
2. Espera a que **todos** los equipos la tengan.
3. Firma las siguientes con la nueva y quita la vieja de `c.keys`.

Los equipos que se salten el paso 1 solo se podrán actualizar por cable. Si no puedes esperar, publica la versión que solo confía en la nueva con las dos firmas:

```bash
python3 tools/sureota.py firmar firmware.bin --llave vieja --llave nueva --llave-saliente
```

## Exigir dos firmas

Para que una sola persona no pueda publicar:

```cpp
c.keys = {LLAVE_ANA, LLAVE_LUIS};
c.minSignatures = 2;
```

`firmar` necesita las dos llaves en la misma computadora: `--llave ana --llave luis`.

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
python3 tools/sureota.py firmar .pio/build/mi_placa/littlefs.bin --archivos \
  --producto mi-producto --hardware placa-v1 --version 1.0.0 --llave mi-producto
```

Llevan su propia versión. Usa `--desde` si necesitan cierto firmware. Vuelve a montarlos al terminar.
