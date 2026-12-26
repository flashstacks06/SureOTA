# Publicar

`firmar` prepara la carpeta `publicar/` con los `.bin` y `manifest.json`. Súbela a cualquier servidor de archivos. **Primero los `.bin` y al final el manifiesto**: si no, un equipo podría ver la versión antes de que exista el archivo.

## Dónde

El servidor debe mandar `Content-Length` (sin `Transfer-Encoding: chunked`). Para reanudar descargas también debe aceptar `Range`; si no lo hace, funciona igual, pero descarga de nuevo lo que ya tenía. Compruébalo:

```bash
curl --http1.0 -s -o /dev/null -D - -r 100- https://ejemplo.com/ota/archivo.bin
```

Debe responder `206` con `Content-Range`.

| Lugar | Notas |
|---|---|
| Tu servidor (nginx, Caddy…) | Una carpeta estática basta |
| GitHub Pages | Los archivos son públicos. Usa la dirección final, sin redirecciones |
| GitHub Releases | `https://github.com/USUARIO/REPO/releases/latest/download/manifest.json`. Redirige a otro dominio, así que `caCert` necesita la raíz de los dos |

Con esa misma orden de `curl`, los servidores de GitHub respondieron bien en diciembre de 2026. No se han probado desde una placa.

## Con SureOTA-Panel

SureOTA-Panel es un servidor aparte, con usuario y contraseña, que guarda las versiones y muestra qué placas están en línea. En lugar de copiar la carpeta:

```bash
python3 tools/sureota.py subir --panel https://panel.ejemplo.com
```

Pide un acceso de terminal, que se crea en la sección Cuenta del panel. Después, el porcentaje se cambia en el panel, no en tu carpeta. En la placa, usa el ejemplo `ConPanel`.

## El certificado raíz

`caCert` es el certificado de la autoridad que firmó el de tu servidor, en formato PEM. Si usas Let's Encrypt, están en [letsencrypt.org/certificates](https://letsencrypt.org/certificates/). Comprueba que es el correcto antes de grabarlo:

```bash
curl --cacert raiz.pem https://ejemplo.com/ota/manifest.json
```

```cpp
static const char RAIZ[] = R"PEM(
-----BEGIN CERTIFICATE-----
...
-----END CERTIFICATE-----
)PEM";
```

Puedes poner varios seguidos. Incluye uno de respaldo: si tu servidor cambia de autoridad y el equipo no la conoce, ya no podrá descargar nada.

## Poco a poco

```bash
python3 tools/sureota.py firmar firmware.bin --llave mi-producto --porcentaje 5
python3 tools/sureota.py porcentaje 1.1.0 25
python3 tools/sureota.py porcentaje 1.1.0 100
```

Sube `manifest.json` después de cada cambio. Al subir el porcentaje, los equipos que ya estaban dentro siguen dentro. En cada versión les toca primero a equipos distintos.

## Si algo sale mal

```bash
python3 tools/sureota.py porcentaje 1.1.0 0    # frena; se puede reanudar
python3 tools/sureota.py retirar 1.1.0         # deja de ofrecerla
```

**Frena primero.** Un equipo que está probando la versión necesita encontrar en el manifiesto un paquete firmado para él. Con 0 % lo sigue encontrando; si retiras el único que había, regresa a la versión anterior.

Los equipos que ya la confirmaron se quedan con ella. Para arreglarlos, publica una versión **mayor**, aunque sea el código anterior con otro número.

## Canales, placas y versiones intermedias

- **Canales:** firma con `--canal beta` y pon `c.channel = "beta"` en tus equipos de prueba.
- **Varias placas:** compila cada una con su nombre en `SUREOTA_ID` y fírmalas todas en la misma carpeta. Cada equipo toma la suya.
- **Versión intermedia:** `--desde 1.5.0` solo la ofrece a equipos con 1.5.0 o más. Los demás pasan primero por otra que sí les toque, así que no la retires.

El manifiesto acepta unas 20 versiones en ESP32 y 5 en ESP8266. Retira las que ya no hagan falta.
