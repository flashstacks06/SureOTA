#!/usr/bin/env python3
"""Pruebas en la computadora: python3 test/run.py

Firma con tools/sureota.py usando llaves desechables y comprueba el resultado con el mismo C++ que corre en el equipo.
La primera vez descarga mbedtls y ArduinoJson (versiones fijas, con huella) a test/.deps.
"""
import base64
import concurrent.futures
import copy
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
DEPS = RAIZ / "test" / ".deps"
CLI = RAIZ / "tools" / "sureota.py"
MBED = ("https://github.com/Mbed-TLS/mbedtls/releases/download/v2.28.8/mbedtls-2.28.8.tar.bz2",
        "241c68402cef653e586be3ce28d57da24598eb0df13fcdea9d99bfce58717132")
JSON = ("https://github.com/bblanchon/ArduinoJson/releases/download/v7.4.2/ArduinoJson-v7.4.2.h",
        "a05ac98f4481d2398c103ca5ffcce8e2fcd7fa2fa1d8d9f38d5757454f448d97")


def descargar(url, sha, destino):
    if not destino.exists() or hashlib.sha256(destino.read_bytes()).hexdigest() != sha:
        print("Descargando", url)
        datos = urllib.request.urlopen(url, timeout=60).read()
        real = hashlib.sha256(datos).hexdigest()
        if real != sha:
            sys.exit(f"Huella inesperada en {url}: {real}")
        destino.write_bytes(datos)
    return destino


def dependencias():
    DEPS.mkdir(exist_ok=True)
    descargar(*JSON, DEPS / "ArduinoJson.h")
    base = DEPS / "mbedtls-2.28.8"
    if not (base / "library" / "libmbedcrypto.a").exists():
        with tarfile.open(descargar(*MBED, DEPS / "mbedtls.tar.bz2")) as t:
            t.extractall(DEPS, filter="data") if hasattr(tarfile, "data_filter") else t.extractall(DEPS)
        subprocess.run(["make", "-j4", "-C", base / "library", "libmbedcrypto.a"], check=True, stdout=subprocess.DEVNULL)
    return base


def cli(*args, ok=True, cwd=None):
    r = subprocess.run([sys.executable, CLI, *map(str, args)], cwd=cwd, env=AMBIENTE, capture_output=True, text=True)
    if (r.returncode == 0) != ok:
        sys.exit(f"sureota.py {' '.join(map(str, args))} -> {r.returncode}\n{r.stdout}{r.stderr}")
    return r.stdout + r.stderr


def firmware(version, *llaves, producto="prod", hardware="hw1", relleno=b"x"):
    publicas = b"".join((LLAVES / f"{k}.pub.pem").read_bytes() for k in llaves)
    return b"\xe9" + f"SUREOTA1|{producto}|{hardware}|{version}|\0".encode() + publicas + relleno * 20000


def datos(p):
    return json.loads(base64.b64decode(p["payload"]))


def con_datos(m, i=0, **cambios):
    """Cambia un campo firmado sin volver a firmar."""
    m = copy.deepcopy(m)
    d = datos(m["packages"][i])
    d.update(cambios)
    m["packages"][i]["payload"] = base64.b64encode(json.dumps(d, separators=(",", ":")).encode()).decode()
    return m


def preparar(t):
    for k in ("uno", "dos", "tres"):
        cli("crear-llave", k)
        shutil.copy(LLAVES / f"{k}.pub.pem", t)
    casos = []

    def caso(nombre, m, espera, version="1.0.0", canal="estable", llaves="1", minimo=1, bajar=0, archivos=0, elegida="1.1.0"):
        (t / f"caso_{nombre}.json").write_text(m if isinstance(m, str) else json.dumps(m))
        casos.append(f"{nombre}|{espera}|{version}|{canal}|{llaves}|{minimo}|{bajar}|{archivos}|{elegida}")

    def publicar(carpeta, contenido, *opciones, llaves=("uno",)):
        b = t / "tmp.bin"
        b.write_bytes(contenido)
        cli("firmar", b, *sum((["--llave", k] for k in llaves), []), "--publicar", t / carpeta, *opciones)
        return json.loads((t / carpeta / "manifest.json").read_text())

    nuevo = firmware("1.1.0", "uno")
    (t / "nuevo.bin").write_bytes(nuevo)
    bueno = publicar("a", nuevo, "--notas", "Mejoras ñ")
    caso("bueno", bueno, "ok")
    cli("verificar", "--publicar", t / "a", "--publica", LLAVES / "uno.pub.pem")
    cli("verificar", "--publicar", t / "a", "--publica", LLAVES / "dos.pub.pem", ok=False)

    # Cambiar cualquier campo firmado invalida la firma (o el paquete ya no es para este equipo).
    for campo, valor in (("version", "9.9.9"), ("size", 5), ("sha256", "0" * 64), ("notes", "otra"), ("image", "filesystem"),
                         ("min_from", "0.0.1"), ("extra", 1)):
        caso(f"alterado_{campo}", con_datos(bueno, **{campo: valor}), "firma_invalida", archivos=1)
    # Ofrecer a este equipo algo firmado para otro producto, hardware o canal.
    for campo, opciones in (("product", {"producto": "otro"}), ("hardware", {"hardware": "hw2"})):
        ajeno = publicar(f"x_{campo}", firmware("1.1.0", "uno", **opciones))
        caso(f"ajeno_{campo}", ajeno, "sin_paquete")
        caso(f"disfrazado_{campo}", con_datos(ajeno, **{campo: datos(bueno["packages"][0])[campo]}), "firma_invalida")
    beta = publicar("beta", nuevo, "--canal", "beta")
    caso("canal_otro", beta, "sin_paquete")
    caso("canal_beta", beta, "ok", canal="beta")
    caso("canal_disfrazado", con_datos(beta, channel="estable"), "firma_invalida")

    # Llaves
    ajena = publicar("b", firmware("1.1.0", "dos"), llaves=("dos",))
    caso("llave_ajena", ajena, "firma_invalida")
    caso("rotacion", ajena, "ok", llaves="12")
    caso("llave_retirada", bueno, "firma_invalida", llaves="2")
    doble = publicar("c", firmware("1.1.0", "uno", "dos"), llaves=("uno", "dos"))
    caso("dos_firmas", doble, "ok", llaves="12", minimo=2)
    caso("dos_firmas_falta", bueno, "firma_invalida", llaves="12", minimo=2)
    repetida = copy.deepcopy(bueno)
    repetida["packages"][0]["signatures"] *= 2
    caso("firma_repetida", repetida, "firma_invalida", llaves="12", minimo=2)
    for nombre, firmas in (("sin_firma", []), ("firma_vacia", [""]), ("firma_basura", ["AAAA"]), ("firma_tipo", 5), ("firma_nula", None)):
        m = copy.deepcopy(bueno)
        m["packages"][0]["signatures"] = firmas
        caso(nombre, m, "firma_invalida")
    m = copy.deepcopy(bueno)
    del m["packages"][0]["signatures"]
    caso("firma_falta", m, "firma_invalida")

    # Versiones
    caso("misma", bueno, "al_dia", version="1.1.0")
    caso("anterior", bueno, "al_dia", version="1.2.0")
    caso("bajar", bueno, "ok", version="1.2.0", bajar=1)
    publicar("d", nuevo)
    dos = publicar("d", firmware("1.2.0", "uno"))
    caso("dos_versiones", dos, "ok", elegida="1.2.0")
    caso("bajar_sin_rebote", dos, "al_dia", version="1.2.0", bajar=1)
    paso = publicar("d", firmware("2.0.0", "uno"), "--desde", "1.2.0")
    caso("intermedia", paso, "ok", elegida="1.2.0")
    caso("intermedia_lista", paso, "ok", version="1.2.0", elegida="2.0.0")
    paso["packages"] = paso["packages"][2:]
    caso("intermedia_falta", paso, "falta_version_intermedia")

    caso("arreglo", publicar("arreglo", firmware("1.3.0", "uno")), "ok", elegida="1.3.0")

    # Porcentaje
    for valor, espera in ((0, "aun_no_toca"), (100, "ok"), (-5, "aun_no_toca"), ("50", "aun_no_toca"), (999, "ok")):
        m = copy.deepcopy(bueno)
        m["packages"][0]["rollout"] = valor
        caso(f"porcentaje_{valor}", m, espera)
    cli("porcentaje", "1.1.0", "0", "--publicar", t / "a")
    caso("porcentaje_cli", (t / "a" / "manifest.json").read_text(), "aun_no_toca")
    cli("porcentaje", "9.0.0", "10", "--publicar", t / "a", ok=False)

    # Archivos
    fs = b"archivos" * 1000
    (t / "fs.bin").write_bytes(fs)
    ops = ("--archivos", "--producto", "prod", "--hardware", "hw1", "--version", "2.0.0")
    archivos = publicar("e", fs, *ops)
    caso("archivos", archivos, "ok", archivos=1, elegida="2.0.0")
    caso("archivos_no", archivos, "sin_paquete")
    caso("firmware_primero", publicar("e", nuevo), "ok", archivos=1)

    # Manifiestos rotos
    for nombre, m in (("vacio", ""), ("lista", "[]"), ("sin_paquetes", '{"sureota":1}'), ("version_formato", '{"sureota":2,"packages":[]}'),
                      ("cortado", json.dumps(bueno)[:200])):
        caso(nombre, m, "manifiesto_invalido")
    caso("nada", '{"sureota":1,"packages":[]}', "sin_paquete")
    caso("paquete_basura", {"sureota": 1, "packages": [5, {}, {"payload": "@@"}, {"payload": "e30="}]}, "manifiesto_invalido")
    caso("basura_y_bueno", {"sureota": 1, "packages": [5, {}] + bueno["packages"]}, "ok")
    caso("nulo_en_version", con_datos(bueno, version="1.1.0\0x"), "manifiesto_invalido")
    (t / "casos.txt").write_text("\n".join(casos) + "\n")

    # Lo que la herramienta debe rechazar
    def rechaza(contenido, *opciones, llave="uno"):
        (t / "malo.bin").write_bytes(contenido)
        cli("firmar", t / "malo.bin", "--llave", llave, "--publicar", t / "z", *opciones, ok=False)
    rechaza(b"hola")
    rechaza(b"\xe9 sin identidad")
    rechaza(firmware("1.1.0", "uno") + b"SUREOTA1|prod|hw1|1.1.1|")
    rechaza(firmware("1.1.0", "uno"), "--version", "1.2.0")
    rechaza(firmware("1.1.0", "uno"), "--porcentaje", "101")
    rechaza(firmware("1.1.0", "uno"), "--canal", "a/b")
    rechaza(firmware("1.1.0", "dos"))  # no lleva la llave con la que se firma
    rechaza(firmware("1.1.0", "uno"), llave="no-existe")
    if (t / "z").exists():
        sys.exit("La herramienta publicó algo que debía rechazar.")
    (t / "malo.bin").write_bytes(firmware("1.1.0", "uno", relleno=b"y"))
    cli("firmar", t / "malo.bin", "--llave", "uno", "--publicar", t / "b2", )
    (t / "malo.bin").write_bytes(nuevo)
    if "otro contenido" not in cli("firmar", t / "malo.bin", "--llave", "uno", "--publicar", t / "b2", ok=False):
        sys.exit("Aceptó dos contenidos con la misma versión.")
    # Cambio de llave: el .bin que solo confía en la nueva debe llevar también la firma nueva, o nunca se confirmaría.
    (t / "malo.bin").write_bytes(firmware("3.0.0", "dos"))
    cli("firmar", t / "malo.bin", "--llave", "uno", "--llave-saliente", "--publicar", t / "cambio", ok=False)
    cli("firmar", t / "malo.bin", "--llave", "uno", "--llave", "dos", "--publicar", t / "cambio", ok=False)
    cli("firmar", t / "malo.bin", "--llave", "uno", "--llave", "dos", "--llave-saliente", "--publicar", t / "cambio")
    cli("crear-llave", "uno", ok=False)
    cli("crear-llave", "cuatro", "--salida", t / "llave.h")
    if "OTA_LLAVE_CUATRO" not in (t / "llave.h").read_text() or "PRIVATE" in (t / "llave.h").read_text():
        sys.exit("El .h de la llave está mal.")
    if (LLAVES / "uno.pem").stat().st_mode & 0o77 or "ENCRYPTED" not in (LLAVES / "uno.pem").read_text():
        sys.exit("La llave privada no quedó protegida.")
    cli("retirar", "1.1.0", "--publicar", t / "d")
    if [datos(p)["version"] for p in json.loads((t / "d" / "manifest.json").read_text())["packages"]] != ["1.2.0", "2.0.0"]:
        sys.exit("retirar no funcionó.")
    probar_servidor(t)


def probar_servidor(t):
    p = subprocess.Popen([sys.executable, CLI, "servir", "--puerto", "0", "--publicar", t / "a"], env=AMBIENTE, stdout=subprocess.PIPE, text=True)
    try:
        base = re.search(r"http://\S+/", p.stdout.readline())[0]
        nombre = "prod-hw1-estable-firmware-1.1.0.bin"
        todo = urllib.request.urlopen(base + nombre, timeout=5).read()
        r = urllib.request.urlopen(urllib.request.Request(base + nombre, headers={"Range": "bytes=100-"}), timeout=5)
        if r.status != 206 or r.read() != todo[100:] or r.headers["Content-Range"] != f"bytes 100-{len(todo) - 1}/{len(todo)}":
            sys.exit("El servidor de prueba no reanuda bien.")
    finally:
        p.terminate()
        p.wait()


def compilar(t, mbed):
    def uno(f):
        o = t / (f.stem + ".o")
        r = subprocess.run([os.environ.get("CXX", "c++"), "-std=gnu++11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                            # GCC da un aviso falso dentro de ArduinoJson; clang no conoce esa opción
                            "-Wno-unknown-warning-option", "-Wno-maybe-uninitialized",
                            "-isystem", str(DEPS), "-isystem", str(mbed / "include"), "-c", str(f), "-o", str(o)])
        return r.returncode, str(o)
    fuentes = [RAIZ / "src/sureota/engine.cpp", RAIZ / "src/sureota/crypto.cpp", RAIZ / "src/sureota/reporter.cpp", RAIZ / "test/test_engine.cpp"]
    with concurrent.futures.ThreadPoolExecutor() as e:
        r = list(e.map(uno, fuentes))
    if any(c for c, _ in r):
        sys.exit("No compiló.")
    subprocess.run([os.environ.get("CXX", "c++"), "-fsanitize=address,undefined", *[o for _, o in r],
                    str(mbed / "library/libmbedcrypto.a"), "-o", str(t / "prueba")], check=True)


if __name__ == "__main__":
    mbed = dependencias()
    with tempfile.TemporaryDirectory() as d:
        t = Path(d)
        LLAVES = t / "llaves"
        AMBIENTE = {**os.environ, "SUREOTA_LLAVES": str(LLAVES), "SUREOTA_CLAVE": "solo-para-pruebas"}
        with concurrent.futures.ThreadPoolExecutor() as e:
            c = e.submit(compilar, t, mbed)
            preparar(t)
            c.result()
        sys.exit(subprocess.run([str(t / "prueba"), str(t)]).returncode)
