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
    r = subprocess.run([sys.executable, CLI, *map(str, args)], cwd=cwd, env=AMBIENTE, stdin=subprocess.DEVNULL, capture_output=True, text=True)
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
        cli("create-key", k)
        shutil.copy(LLAVES / f"{k}.pub.pem", t)
    casos = []

    def caso(nombre, m, espera, version="1.0.0", canal="stable", llaves="1", minimo=1, bajar=0, archivos=0, elegida="1.1.0"):
        (t / f"caso_{nombre}.json").write_text(m if isinstance(m, str) else json.dumps(m))
        casos.append(f"{nombre}|{espera}|{version}|{canal}|{llaves}|{minimo}|{bajar}|{archivos}|{elegida}")

    def publicar(carpeta, contenido, *opciones, llaves=("uno",)):
        b = t / "tmp.bin"
        b.write_bytes(contenido)
        cli("sign", b, *sum((["--key", k] for k in llaves), []), "--dir", t / carpeta, *opciones)
        return json.loads((t / carpeta / "manifest.json").read_text())

    nuevo = firmware("1.1.0", "uno")
    (t / "nuevo.bin").write_bytes(nuevo)
    bueno = publicar("a", nuevo, "--notes", "Mejoras ñ")
    caso("bueno", bueno, "ok")
    cli("verify", "--dir", t / "a", "--public-key", LLAVES / "uno.pub.pem")
    cli("verify", "--dir", t / "a", "--public-key", LLAVES / "dos.pub.pem", ok=False)

    # Cambiar cualquier campo firmado invalida la firma (o el paquete ya no es para este equipo).
    for campo, valor in (("version", "9.9.9"), ("size", 5), ("sha256", "0" * 64), ("notes", "otra"), ("image", "filesystem"),
                         ("min_from", "0.0.1"), ("extra", 1)):
        caso(f"alterado_{campo}", con_datos(bueno, **{campo: valor}), "bad_signature", archivos=1)
    # Ofrecer a este equipo algo firmado para otro producto, hardware o canal.
    for campo, opciones in (("product", {"producto": "otro"}), ("hardware", {"hardware": "hw2"})):
        ajeno = publicar(f"x_{campo}", firmware("1.1.0", "uno", **opciones))
        caso(f"ajeno_{campo}", ajeno, "no_match")
        caso(f"disfrazado_{campo}", con_datos(ajeno, **{campo: datos(bueno["packages"][0])[campo]}), "bad_signature")
    beta = publicar("beta", nuevo, "--channel", "beta")
    caso("canal_otro", beta, "no_match")
    caso("canal_beta", beta, "ok", canal="beta")
    caso("canal_disfrazado", con_datos(beta, channel="stable"), "bad_signature")

    # Llaves
    ajena = publicar("b", firmware("1.1.0", "dos"), llaves=("dos",))
    caso("llave_ajena", ajena, "bad_signature")
    caso("rotacion", ajena, "ok", llaves="12")
    caso("llave_retirada", bueno, "bad_signature", llaves="2")
    doble = publicar("c", firmware("1.1.0", "uno", "dos"), llaves=("uno", "dos"))
    caso("dos_firmas", doble, "ok", llaves="12", minimo=2)
    caso("dos_firmas_falta", bueno, "bad_signature", llaves="12", minimo=2)
    repetida = copy.deepcopy(bueno)
    repetida["packages"][0]["signatures"] *= 2
    caso("firma_repetida", repetida, "bad_signature", llaves="12", minimo=2)
    for nombre, firmas in (("sin_firma", []), ("firma_vacia", [""]), ("firma_basura", ["AAAA"]), ("firma_tipo", 5), ("firma_nula", None)):
        m = copy.deepcopy(bueno)
        m["packages"][0]["signatures"] = firmas
        caso(nombre, m, "bad_signature")
    m = copy.deepcopy(bueno)
    del m["packages"][0]["signatures"]
    caso("firma_falta", m, "bad_signature")

    # Versiones
    caso("misma", bueno, "up_to_date", version="1.1.0")
    caso("anterior", bueno, "up_to_date", version="1.2.0")
    caso("bajar", bueno, "ok", version="1.2.0", bajar=1)
    publicar("d", nuevo)
    dos = publicar("d", firmware("1.2.0", "uno"))
    caso("dos_versiones", dos, "ok", elegida="1.2.0")
    caso("bajar_sin_rebote", dos, "up_to_date", version="1.2.0", bajar=1)
    paso = publicar("d", firmware("2.0.0", "uno"), "--min-from", "1.2.0")
    caso("intermedia", paso, "ok", elegida="1.2.0")
    caso("intermedia_lista", paso, "ok", version="1.2.0", elegida="2.0.0")
    paso["packages"] = paso["packages"][2:]
    caso("intermedia_falta", paso, "needs_newer_version")

    caso("arreglo", publicar("arreglo", firmware("1.3.0", "uno")), "ok", elegida="1.3.0")

    # Porcentaje
    for valor, espera in ((0, "not_in_rollout"), (100, "ok"), (-5, "not_in_rollout"), ("50", "not_in_rollout"), (999, "ok")):
        m = copy.deepcopy(bueno)
        m["packages"][0]["rollout"] = valor
        caso(f"porcentaje_{valor}", m, espera)
    cli("rollout", "1.1.0", "0", "--dir", t / "a")
    caso("porcentaje_cli", (t / "a" / "manifest.json").read_text(), "not_in_rollout")
    cli("rollout", "9.0.0", "10", "--dir", t / "a", ok=False)

    # Archivos
    fs = b"archivos" * 1000
    (t / "fs.bin").write_bytes(fs)
    ops = ("--fs", "--product", "prod", "--hardware", "hw1", "--version", "2.0.0")
    archivos = publicar("e", fs, *ops)
    caso("archivos", archivos, "ok", archivos=1, elegida="2.0.0")
    caso("archivos_no", archivos, "no_match")
    caso("firmware_primero", publicar("e", nuevo), "ok", archivos=1)

    # Manifiestos rotos
    for nombre, m in (("vacio", ""), ("lista", "[]"), ("sin_paquetes", '{"sureota":1}'), ("version_formato", '{"sureota":2,"packages":[]}'),
                      ("cortado", json.dumps(bueno)[:200])):
        caso(nombre, m, "bad_manifest")
    caso("nada", '{"sureota":1,"packages":[]}', "no_match")
    caso("paquete_basura", {"sureota": 1, "packages": [5, {}, {"payload": "@@"}, {"payload": "e30="}]}, "bad_manifest")
    caso("basura_y_bueno", {"sureota": 1, "packages": [5, {}] + bueno["packages"]}, "ok")
    caso("nulo_en_version", con_datos(bueno, version="1.1.0\0x"), "bad_manifest")
    (t / "casos.txt").write_text("\n".join(casos) + "\n")

    # Lo que la herramienta debe rechazar
    def rechaza(contenido, *opciones, llave="uno"):
        (t / "malo.bin").write_bytes(contenido)
        cli("sign", t / "malo.bin", "--key", llave, "--dir", t / "z", *opciones, ok=False)
    rechaza(b"hola")
    rechaza(b"\xe9 sin identidad")
    rechaza(firmware("1.1.0", "uno") + b"SUREOTA1|prod|hw1|1.1.1|")
    rechaza(firmware("1.1.0", "uno"), "--version", "1.2.0")
    rechaza(firmware("1.1.0", "uno"), "--rollout", "101")
    rechaza(firmware("1.1.0", "uno"), "--channel", "a/b")
    rechaza(firmware("1.1.0", "dos"))  # no lleva la llave con la que se firma
    rechaza(firmware("1.1.0", "uno"), llave="no-existe")
    # .merged.bin de Arduino: arranque, tabla de particiones en 0x8000 y después el firmware.
    entrada = b"\xaa\x50" + bytes(30)
    rechaza(b"\xe9".ljust(0x8000, b"\xff") + entrada * 2 + firmware("1.1.0", "uno"))
    if (t / "z").exists():
        sys.exit("La herramienta publicó algo que debía rechazar.")
    (t / "malo.bin").write_bytes(firmware("1.1.0", "uno", relleno=b"y"))
    cli("sign", t / "malo.bin", "--key", "uno", "--dir", t / "b2", )
    (t / "malo.bin").write_bytes(nuevo)
    if "different content" not in cli("sign", t / "malo.bin", "--key", "uno", "--dir", t / "b2", ok=False):
        sys.exit("Aceptó dos contenidos con la misma versión.")
    # Cambio de llave: el .bin que solo confía en la nueva debe llevar también la firma nueva, o nunca se confirmaría.
    (t / "malo.bin").write_bytes(firmware("3.0.0", "dos"))
    cli("sign", t / "malo.bin", "--key", "uno", "--outgoing-key", "--dir", t / "cambio", ok=False)
    cli("sign", t / "malo.bin", "--key", "uno", "--key", "dos", "--dir", t / "cambio", ok=False)
    cli("sign", t / "malo.bin", "--key", "uno", "--key", "dos", "--outgoing-key", "--dir", t / "cambio")
    cli("create-key", "uno", ok=False)
    cli("create-key", "uno", "--out", t / "reuso.h")
    if "OTA_KEY_UNO" not in (t / "reuso.h").read_text():
        sys.exit("No reutilizó la llave para la cabecera.")
    cli("create-key", "cuatro", "--out", t / "llave.h")
    if "OTA_KEY_CUATRO" not in (t / "llave.h").read_text() or "PRIVATE" in (t / "llave.h").read_text():
        sys.exit("El .h de la llave está mal.")
    if (LLAVES / "uno.pem").stat().st_mode & 0o77 or "ENCRYPTED" not in (LLAVES / "uno.pem").read_text():
        sys.exit("La llave privada no quedó protegida.")
    cli("withdraw", "1.1.0", "--dir", t / "d")
    if [datos(p)["version"] for p in json.loads((t / "d" / "manifest.json").read_text())["packages"]] != ["1.2.0", "2.0.0"]:
        sys.exit("retirar no funcionó.")
    # Proyecto nuevo: crea la llave, la reutiliza y no pisa una carpeta que ya existe.
    cli("new", "mi.riego", cwd=t)
    cli("new", "mi.riego", cwd=t, ok=False)
    hecho = {x: (t / "mi.riego" / x).read_text() for x in ("platformio.ini", ".gitignore", "src/main.cpp", "src/ota_key.h", "src/wifi_config.h")}
    if ('SUREOTA_ID("mi.riego", "esp32dev", "1.0.0")' not in hecho["src/main.cpp"] or "{OTA_KEY_MI_RIEGO}" not in hecho["src/main.cpp"]
            or "OTA_KEY_MI_RIEGO[]" not in hecho["src/ota_key.h"] or "src/wifi_config.h" not in hecho[".gitignore"]
            or re.search("@[A-Z]+@|PRIVATE", "".join(hecho.values()))):
        sys.exit("El proyecto nuevo salió mal.")
    shutil.rmtree(t / "mi.riego")
    if "existing key" not in cli("new", "mi.riego", "--board", "d1_mini", cwd=t) or "espressif8266" not in (t / "mi.riego" / "platformio.ini").read_text():
        sys.exit("El proyecto nuevo no reutilizó la llave o la plataforma está mal.")
    cli("new", "nodo", "--board", "nodemcu-32s", cwd=t)
    if "espressif32" not in (t / "nodo" / "platformio.ini").read_text():
        sys.exit("nodemcu-32s es un ESP32.")
    cli("new", "otro", "--board", "esp32-h2-devkitm-1", cwd=t, ok=False)
    if (t / "otro").exists() or (LLAVES / "otro.pem").exists():
        sys.exit("Un proyecto rechazado dejó archivos.")
    # Sketch para Arduino IDE: el .ino se llama como la carpeta y no queda nada de PlatformIO.
    salida = cli("new", "riego", "--arduino", cwd=t)
    if ({x.name for x in (t / "riego").iterdir()} != {"riego.ino", "ota_key.h", "wifi_config.h", ".gitignore"} or "pio" in salida
            or 'SUREOTA_ID("riego", "board-v1", "1.0.0")' not in (t / "riego" / "riego.ino").read_text()
            or "\nwifi_config.h\n" not in (t / "riego" / ".gitignore").read_text()):
        sys.exit("El sketch nuevo salió mal.")
    for nombre in (".riego", "riego."):
        cli("new", nombre, "--arduino", cwd=t, ok=False)
        if (LLAVES / f"{nombre}.pem").exists():
            sys.exit("Un sketch rechazado dejó una llave.")
    # Los nombres en español de la 0.1.0 siguen funcionando.
    viejo = {**{k: v for k, v in AMBIENTE.items() if k not in ("SUREOTA_KEYS", "SUREOTA_PASSWORD")},
             "SUREOTA_LLAVES": str(t / "es"), "SUREOTA_CLAVE": "otra"}
    def es(*args):
        subprocess.run([sys.executable, CLI, *map(str, args)], env=viejo, check=True, capture_output=True, cwd=t)
    es("crear-llave", "vieja", "--salida", t / "vieja.h")
    (t / "vieja.bin").write_bytes(b"\xe9SUREOTA1|prod|hw1|1.0.0|" + (t / "es" / "vieja.pub.pem").read_bytes())
    es("firmar", "vieja.bin", "--llave=vieja", "--canal", "estable", "--porcentaje", "10", "--notas", "hola", "--publicar", "publicar")
    es("porcentaje", "1.0.0", "50")  # sin --publicar: encuentra la carpeta de la 0.1.0
    es("verificar", "--publica", t / "es" / "vieja.pub.pem")
    p = json.loads((t / "publicar" / "manifest.json").read_text())["packages"][0]
    if p["rollout"] != 50 or datos(p)["channel"] != "estable" or datos(p)["notes"] != "hola":
        sys.exit("Los nombres en español dejaron de funcionar.")
    probar_sin_firma(t, nuevo)
    probar_servidor(t)


def probar_sin_firma(t, con_llave):
    def binario(carpeta, nombre, contenido):
        ruta = t / carpeta / "build" / nombre / "s.ino.bin"
        ruta.parent.mkdir(parents=True)
        ruta.write_bytes(contenido)

    for nombre, extra, codigo in (("libre", ("--arduino",), "libre.ino"), ("libre-pio", (), "src/main.cpp")):
        cli("new", nombre, "--unsigned", *extra, cwd=t)
        hecho = (t / nombre / codigo).read_text()
        if ("c.allowUnsigned = true;" not in hecho or "ota_key" in hecho or "c.keys" in hecho or re.search("@[A-Z_]+@", hecho)
                or list((t / nombre).rglob("ota_key.h")) or (LLAVES / f"{nombre}.pem").exists()):
            sys.exit("El proyecto sin firma salió mal.")
    # mbedTLS deja el encabezado suelto en cualquier binario: eso no es una llave.
    libre = firmware("1.1.0") + b"-----BEGIN PUBLIC KEY-----\0-----END PUBLIC KEY-----\0"
    cli("send", "--no-serve", cwd=t / "libre", ok=False)  # sin compilar
    binario("libre", "esp32", libre)
    if "UNSIGNED" not in cli("send", "--no-serve", cwd=t / "libre"):
        sys.exit("send no publicó sin firma.")
    if json.loads((t / "libre" / "publish" / "manifest.json").read_text())["packages"][0]["signatures"] != []:
        sys.exit("Lo publicado sin firma lleva firmas.")
    d = t / "libre" / "publish"
    if "UNSIGNED" not in cli("verify", "--dir", d):
        sys.exit("verify no avisó que va sin firma.")
    cli("verify", "--dir", d, "--public-key", LLAVES / "uno.pub.pem", ok=False)
    cli("verify", "--dir", t / "a", ok=False)  # lo firmado no se da por bueno sin llave
    binario("libre", "esp32c3", libre)
    if "several builds" not in cli("send", "--no-serve", cwd=t / "libre", ok=False):
        sys.exit("send eligió entre varios sin preguntar.")
    cli("sign", t / "libre" / "build" / "esp32" / "s.ino.bin", "--dir", t / "y", ok=False)  # ni --key ni --unsigned
    cli("sign", t / "libre" / "build" / "esp32" / "s.ino.bin", "--key", "uno", "--unsigned", "--dir", t / "y", ok=False)
    (t / "con.bin").write_bytes(con_llave)
    cli("sign", t / "con.bin", "--unsigned", "--dir", t / "y", ok=False)  # ese firmware exige firma
    binario("firmado", "esp32", con_llave)
    if "Signed" not in cli("send", "--no-serve", cwd=t / "firmado"):
        sys.exit("send no firmó.")
    cli("verify", "--dir", t / "firmado" / "publish", "--public-key", LLAVES / "uno.pub.pem")
    (t / "ajena.bin").write_bytes(con_llave.replace(b"KEY-----\nM", b"KEY-----\nN"))
    cli("send", t / "ajena.bin", "--no-serve", "--dir", t / "y", ok=False)  # llave que no está: nunca sin firma
    if (t / "y").exists():
        sys.exit("Se publicó algo que debía rechazarse.")


def probar_servidor(t):
    p = subprocess.Popen([sys.executable, CLI, "serve", "--port", "0", "--dir", t / "a"], env=AMBIENTE, stdout=subprocess.PIPE, text=True)
    try:
        base = re.search(r"http://\S+/", p.stdout.readline())[0]
        nombre = "prod-hw1-stable-firmware-1.1.0.bin"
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
        AMBIENTE = {**os.environ, "SUREOTA_KEYS": str(LLAVES), "SUREOTA_PASSWORD": "solo-para-pruebas"}
        with concurrent.futures.ThreadPoolExecutor() as e:
            c = e.submit(compilar, t, mbed)
            preparar(t)
            c.result()
        sys.exit(subprocess.run([str(t / "prueba"), str(t)]).returncode)
