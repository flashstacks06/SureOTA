#!/usr/bin/env python3
"""SureOTA: crea llaves, firma versiones y arma la carpeta que se publica. Solo necesita Python 3.8+ y openssl.

  sureota.py crear-llave NOMBRE [--salida src/ota_llave.h]
  sureota.py firmar FIRMWARE.bin --llave NOMBRE [--publicar publicar] [--porcentaje 100] ...
  sureota.py firmar ARCHIVOS.bin --llave NOMBRE --archivos --producto P --hardware H --version 1.2.3
  sureota.py porcentaje 1.2.3 25        cambia a cuántos equipos les toca (no pide la llave)
  sureota.py retirar 1.2.3              deja de ofrecer una versión
  sureota.py verificar --publica llave.pub.pem
  sureota.py subir --panel https://...   sube a SureOTA-Panel lo que falte (acceso en SUREOTA_ACCESO)
  sureota.py servir                     servidor de prueba en esta computadora

Las llaves privadas quedan en ~/.sureota, cifradas con contraseña. La contraseña la pide openssl: este programa no la ve.
"""
import argparse
import base64
import getpass
import hashlib
import http.server
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request
from pathlib import Path

PREFIJO = b"sureota-v1\n"  # igual que SIGNATURE_PREFIX en src/sureota/crypto.h
CARPETA = Path(os.environ.get("SUREOTA_LLAVES") or Path.home() / ".sureota")
NOMBRE = re.compile(r"[A-Za-z0-9._-]{1,32}\Z")
VERSION = re.compile(r"\d{1,5}\.\d{1,5}\.\d{1,5}\Z", re.A)
IDENTIDAD = re.compile(rb"SUREOTA1\|([A-Za-z0-9._-]{1,32})\|([A-Za-z0-9._-]{1,32})\|(\d{1,5}\.\d{1,5}\.\d{1,5})\|")
MAX_MANIFIESTO = 16384  # igual que maxManifestBytes


def error(texto):
    sys.exit(f"Error: {texto}")


def openssl(*args, **kw):
    programa = shutil.which("openssl")
    if not programa:
        error("falta openssl.")
    if os.environ.get("SUREOTA_CLAVE"):
        kw.setdefault("stdin", subprocess.DEVNULL)  # openssl falla si la entrada es un socket (pasa en algunos CI)
    return subprocess.run([programa, *map(str, args)], **kw)


def clave(opcion):
    """Para automatizar: la contraseña puede venir en la variable SUREOTA_CLAVE."""
    return [opcion, "env:SUREOTA_CLAVE"] if os.environ.get("SUREOTA_CLAVE") else []


def escribir(ruta, texto):
    """Reemplaza el archivo de una vez: un equipo nunca descarga un manifiesto a medias."""
    ruta.parent.mkdir(parents=True, exist_ok=True)
    temporal = ruta.with_name(ruta.name + ".nuevo")
    temporal.write_text(texto, encoding="utf-8")
    os.replace(temporal, ruta)


def rutas_llave(nombre):
    if not NOMBRE.match(nombre):
        error(f"nombre de llave no válido: {nombre}")
    return CARPETA / f"{nombre}.pem", CARPETA / f"{nombre}.pub.pem"


# ---- Llaves ----------------------------------------------------------------------------------------------------------

def crear_llave(a):
    privada, publica = rutas_llave(a.nombre)
    salida = Path(a.salida) if a.salida else None
    if salida and salida.exists():
        error(f"{salida} ya existe. Cambiar la llave de equipos ya instalados los dejaría sin actualizaciones "
              "(ver «Cambiar de llave» en el README).")
    if privada.exists():
        error(f"{privada} ya existe.")
    CARPETA.mkdir(mode=0o700, parents=True, exist_ok=True)
    if not os.environ.get("SUREOTA_CLAVE"):
        print("Elige una contraseña para la llave (no se ve al escribir).")
    temporal = privada.with_suffix(".nueva")
    temporal.unlink(missing_ok=True)
    anterior = os.umask(0o077)
    try:
        r = openssl("genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256", "-pkeyopt",
                    "ec_param_enc:named_curve", "-aes-256-cbc", *clave("-pass"), "-out", temporal)
        if r.returncode or not temporal.exists() or b"ENCRYPTED" not in temporal.read_bytes():
            temporal.unlink(missing_ok=True)
            error("no se creó la llave.")
        print("Escríbela otra vez para sacar la llave pública." if not clave("-pass") else "")
        r = openssl("pkey", "-in", temporal, *clave("-passin"), "-pubout", stdout=subprocess.PIPE)
        if r.returncode:
            temporal.unlink(missing_ok=True)
            error("no se pudo leer la llave. Vuelve a intentarlo.")
    finally:
        os.umask(anterior)
    publica.write_bytes(r.stdout)
    temporal.rename(privada)
    if salida:
        nombre = "OTA_LLAVE_" + re.sub(r"\W", "_", a.nombre).upper()
        escribir(salida, "// Llave PÚBLICA: no es secreta. Los equipos solo aceptan versiones firmadas con su par privado.\n"
                         f'#pragma once\nstatic const char {nombre}[] = R"PEM({r.stdout.decode()})PEM";\n')
        print(f"Pública en C++ ({nombre}): {salida}")
    print(f"Privada: {privada}\nPública: {publica}\n"
          "Guarda una copia de la privada fuera de esta computadora: si la pierdes, ya no podrás actualizar los equipos.")


def firma_ok(publica, datos, firma):
    with tempfile.TemporaryDirectory() as d:
        m, f = Path(d, "m"), Path(d, "f")
        m.write_bytes(PREFIJO + datos)
        f.write_bytes(firma)
        r = openssl("dgst", "-sha256", "-verify", publica, "-signature", f, m, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return r.returncode == 0


def hacer_firma(nombre, datos):
    privada, publica = rutas_llave(nombre)
    if not privada.exists() or not publica.exists():
        error(f"no existe la llave «{nombre}» en {CARPETA}.")
    with tempfile.TemporaryDirectory() as d:
        m, f = Path(d, "m"), Path(d, "f")
        m.write_bytes(PREFIJO + datos)
        if not clave("-passin"):
            print(f"Contraseña de la llave «{nombre}»:")
        if openssl("dgst", "-sha256", "-sign", privada, *clave("-passin"), "-out", f, m).returncode:
            error("no se pudo firmar (¿contraseña equivocada?).")
        firma = f.read_bytes()
    if not firma_ok(publica, datos, firma):
        error("la firma no coincide con la llave pública guardada.")
    return base64.b64encode(firma).decode()


# ---- Manifiesto ------------------------------------------------------------------------------------------------------

def leer_manifiesto(carpeta, obligatorio=True):
    ruta = Path(carpeta) / "manifest.json"
    if not ruta.exists():
        if obligatorio:
            error(f"no existe {ruta}.")
        return {"sureota": 1, "packages": []}
    m = json.loads(ruta.read_text(encoding="utf-8"))
    if m.get("sureota") != 1:
        error(f"{ruta} no es un manifiesto de SureOTA.")
    return m


def guardar_manifiesto(carpeta, m):
    texto = json.dumps(m, indent=1) + "\n"
    if len(texto) > MAX_MANIFIESTO:
        error(f"el manifiesto mide {len(texto)} bytes y los equipos aceptan {MAX_MANIFIESTO}. Retira versiones viejas.")
    escribir(Path(carpeta) / "manifest.json", texto)


def datos_de(paquete):
    return json.loads(base64.b64decode(paquete["payload"]))


def destino(d):
    return tuple(d[k] for k in ("product", "hardware", "channel", "image", "version"))


def porcentaje_ok(texto):
    n = int(texto)
    if not 0 <= n <= 100:
        raise argparse.ArgumentTypeError("debe ir de 0 a 100")
    return n


def firmar(a):
    origen = Path(a.bin)
    contenido = origen.read_bytes() if origen.is_file() else error(f"no existe {origen}.")
    producto, hardware, version = a.producto, a.hardware, a.version
    if a.archivos:
        if not (producto and hardware and version):
            error("con --archivos hacen falta --producto, --hardware y --version.")
    else:
        if contenido[:1] != b"\xe9":
            error("no es un firmware de ESP32. Si son archivos (LittleFS/SPIFFS) usa --archivos.")
        ids = set(IDENTIDAD.findall(contenido))
        if len(ids) != 1:
            error("el .bin debe tener una sola identidad. Usa SUREOTA_ID(...) en la configuración y compila de nuevo.")
        leido = [x.decode() for x in ids.pop()]
        for pedido, real in zip((producto, hardware, version), leido):
            if pedido and pedido != real:
                error(f"el .bin dice «{real}», no «{pedido}».")
        producto, hardware, version = leido
        # Una versión sin la llave con la que se firma ya no podría recibir la siguiente.
        sin = [n for n in a.llave if "".join(rutas_llave(n)[1].read_text().split()).encode() not in b"".join(contenido.split())] \
            if all(rutas_llave(n)[1].exists() for n in a.llave) else []
        if len(sin) == len(a.llave) and sin:
            error("el .bin no lleva dentro ninguna de las llaves con las que lo firmas: después de instalarlo no podría "
                  "comprobar nada y se regresaría. Fírmalo también con una llave en la que confíe.")
        if sin and not a.llave_saliente:
            error(f"el .bin no lleva dentro la llave pública «{', '.join(sin)}»: después de instalarlo rechazaría lo que "
                  "firmes con ella. Si es a propósito (cambio de llave), agrega --llave-saliente.")
    for nombre, valor, patron in (("producto", producto, NOMBRE), ("hardware", hardware, NOMBRE), ("canal", a.canal, NOMBRE),
                                  ("versión", version, VERSION)):
        if not patron.match(valor):
            error(f"{nombre} no válido: {valor}")
    if a.desde and not VERSION.match(a.desde):
        error(f"versión no válida: {a.desde}")
    if len(a.notas.encode()) > 500:
        error("las notas pueden medir hasta 500 bytes.")
    if len(set(a.llave)) != len(a.llave) or len(a.llave) > 4:
        error("usa de 1 a 4 llaves distintas.")

    d = {"v": 1, "product": producto, "hardware": hardware, "channel": a.canal, "version": version,
         "image": "filesystem" if a.archivos else "firmware", "size": len(contenido),
         "sha256": hashlib.sha256(contenido).hexdigest()}
    if a.desde:
        d["min_from"] = a.desde
    if a.notas:
        d["notes"] = a.notas
    carpeta = Path(a.publicar)
    m = leer_manifiesto(carpeta, obligatorio=False)
    otros = []
    for p in m["packages"]:
        previo = datos_de(p)
        if destino(previo) != destino(d):
            otros.append(p)
        elif previo["sha256"] != d["sha256"]:
            error(f"la versión {version} ya se publicó con otro contenido. Sube el número de versión.")
    datos = json.dumps(d, separators=(",", ":"), ensure_ascii=False).encode()
    firmas = [hacer_firma(n, datos) for n in a.llave]
    archivo = f"{producto}-{hardware}-{a.canal}-{d['image']}-{version}.bin"
    carpeta.mkdir(parents=True, exist_ok=True)
    (carpeta / archivo).write_bytes(contenido)
    m["packages"] = otros + [{"payload": base64.b64encode(datos).decode(), "signatures": firmas,
                              "url": (a.url_base.rstrip("/") + "/" if a.url_base else "") + archivo, "rollout": a.porcentaje}]
    guardar_manifiesto(carpeta, m)  # al final: nunca anuncia un .bin que todavía no está
    print(f"Firmado {producto}/{hardware} {version} (canal {a.canal}, {a.porcentaje}% de los equipos).\n"
          f"Sube la carpeta {carpeta}/ a tu servidor: primero los .bin y al final manifest.json.")


def elegir(m, a):
    elegidos = [p for p in m["packages"] if all(
        not quiere or datos_de(p)[k] == quiere
        for k, quiere in (("version", a.version), ("product", a.producto), ("hardware", a.hardware), ("channel", a.canal)))]
    if not elegidos:
        error("ningún paquete coincide.")
    return elegidos


def porcentaje(a):
    m = leer_manifiesto(a.publicar)
    for p in elegir(m, a):
        p["rollout"] = a.valor
        print("{}/{} {} {} {}".format(*destino(datos_de(p))), f"-> {a.valor}%")
    guardar_manifiesto(a.publicar, m)


def retirar(a):
    m = leer_manifiesto(a.publicar)
    fuera = elegir(m, a)
    for p in fuera:
        print("Retirado: {}/{} {} {} {}".format(*destino(datos_de(p))))
    m["packages"] = [p for p in m["packages"] if p not in fuera]
    guardar_manifiesto(a.publicar, m)
    print("Los .bin no se borraron.")


def verificar(a):
    m = leer_manifiesto(a.publicar)
    malos = 0
    for p in m["packages"]:
        datos = base64.b64decode(p["payload"])
        d = json.loads(datos)
        buenas = sum(any(firma_ok(k, datos, base64.b64decode(f)) for f in p["signatures"]) for k in a.publica)
        archivo = Path(a.publicar) / p["url"].rsplit("/", 1)[-1]
        contenido = archivo.read_bytes() if archivo.is_file() else b""
        ok = buenas == len(a.publica) and len(contenido) == d["size"] and hashlib.sha256(contenido).hexdigest() == d["sha256"]
        malos += not ok
        print("OK  " if ok else "MAL ", "{}/{} {} {} {}".format(*destino(d)), f"{p.get('rollout', 100)}%")
    if malos or not m["packages"]:
        sys.exit(1)


class SinRedirigir(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a):
        return None  # el acceso no se manda a otro servidor


def subir(a):
    panel = a.panel.rstrip("/")
    if not re.match(r"https://|http://(localhost|127\.0\.0\.1)(:|$)", panel):
        error("la dirección del panel debe ser https://")
    acceso = os.environ.get("SUREOTA_ACCESO") or getpass.getpass("Acceso de terminal (se crea en el panel, en Cuenta): ")
    abrir = urllib.request.build_opener(SinRedirigir)

    def pedir(metodo, ruta, cuerpo, tipo):
        q = urllib.request.Request(panel + ruta, data=cuerpo, method=metodo,
                                   headers={"Authorization": f"Bearer {acceso.strip()}", "Content-Type": tipo})
        try:
            with abrir.open(q, timeout=120) as r:
                return json.loads(r.read())
        except urllib.error.HTTPError as e:
            try:
                texto = json.loads(e.read())["error"]
            except (ValueError, KeyError, TypeError):
                texto = f"el panel respondió {e.code}"
            error(texto)
        except OSError as e:
            error(f"no se pudo conectar con el panel: {e}")

    for p in elegir(leer_manifiesto(a.publicar), a):
        nombre = "{}/{} {} {} {}".format(*destino(datos_de(p)))
        archivo = Path(a.publicar) / p["url"].rsplit("/", 1)[-1]
        if not archivo.is_file():
            error(f"falta {archivo}")
        r = pedir("POST", "/api/releases", json.dumps({k: p[k] for k in ("payload", "signatures", "rollout")}).encode(), "application/json")
        if r["ready"]:
            print("Ya estaba:", nombre)
            continue
        pedir("PUT", f"/api/releases/{r['id']}/bin", archivo.read_bytes(), "application/octet-stream")
        print("Subida:", nombre, f"{p['rollout']}%")
    print("Desde ahora el porcentaje se cambia en el panel.")


# ---- Servidor de prueba ----------------------------------------------------------------------------------------------

class Servidor(http.server.SimpleHTTPRequestHandler):
    """Como el de Python, pero entiende «Range: bytes=N-» para probar la reanudación."""

    def do_GET(self):
        m = re.fullmatch(r"bytes=(\d+)-", self.headers.get("Range", ""))
        ruta = Path(self.translate_path(self.path))
        if not m or not ruta.is_file():
            return super().do_GET()
        datos, inicio = ruta.read_bytes(), int(m[1])
        if inicio >= len(datos):
            self.send_response(416)
            self.send_header("Content-Range", f"bytes */{len(datos)}")
            self.send_header("Content-Length", "0")
            return self.end_headers()
        self.send_response(206)
        self.send_header("Content-Range", f"bytes {inicio}-{len(datos) - 1}/{len(datos)}")
        self.send_header("Content-Length", str(len(datos) - inicio))
        self.end_headers()
        self.wfile.write(datos[inicio:])

    def list_directory(self, path):
        self.send_error(404)


def servir(a):
    leer_manifiesto(a.publicar)
    host = "0.0.0.0" if a.red else "127.0.0.1"
    with http.server.ThreadingHTTPServer((host, a.puerto), lambda *x: Servidor(*x, directory=str(a.publicar))) as s:
        print(f"http://{host}:{s.server_address[1]}/manifest.json  (solo para pruebas; Ctrl+C para terminar)", flush=True)
        try:
            s.serve_forever()
        except KeyboardInterrupt:
            pass


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="orden", required=True)
    c = s.add_parser("crear-llave")
    c.add_argument("nombre")
    c.add_argument("--salida", help="archivo .h para la llave pública")
    c.set_defaults(f=crear_llave)
    c = s.add_parser("firmar")
    c.add_argument("bin")
    c.add_argument("--llave", action="append", required=True, help="se puede repetir")
    c.add_argument("--archivos", action="store_true", help="es una imagen LittleFS/SPIFFS")
    for x in ("--producto", "--hardware", "--version"):
        c.add_argument(x)
    c.add_argument("--canal", default="estable")
    c.add_argument("--desde", help="versión mínima de firmware que debe tener el equipo")
    c.add_argument("--notas", default="")
    c.add_argument("--porcentaje", type=porcentaje_ok, default=100)
    c.add_argument("--url-base", default="", help="si los .bin están en otro lugar que el manifiesto")
    c.add_argument("--llave-saliente", action="store_true", help="el .bin nuevo ya no confía en alguna de las llaves con las que se firma")
    c.set_defaults(f=firmar)
    for nombre, f in (("porcentaje", porcentaje), ("retirar", retirar)):
        c = s.add_parser(nombre)
        c.add_argument("version")
        if f is porcentaje:
            c.add_argument("valor", type=porcentaje_ok)
        for x in ("--producto", "--hardware", "--canal"):
            c.add_argument(x)
        c.set_defaults(f=f)
    c = s.add_parser("verificar")
    c.add_argument("--publica", action="append", required=True)
    c.set_defaults(f=verificar)
    c = s.add_parser("subir")
    c.add_argument("--panel", required=True)
    c.add_argument("--version")
    for x in ("--producto", "--hardware", "--canal"):
        c.add_argument(x)
    c.set_defaults(f=subir)
    c = s.add_parser("servir")
    c.add_argument("--puerto", type=int, default=8000)
    c.add_argument("--red", action="store_true", help="visible para otros equipos de tu red")
    c.set_defaults(f=servir)
    for nombre, c in s.choices.items():
        if nombre != "crear-llave":
            c.add_argument("--publicar", default="publicar", help="carpeta que se sube al servidor")
    a = p.parse_args()
    a.f(a)


if __name__ == "__main__":
    main()
