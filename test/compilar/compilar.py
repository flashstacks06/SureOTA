#!/usr/bin/env python3
"""Compila los ejemplos para los chips de platformio.ini y revisa en cada binario que el regreso automático quedó activo."""
import configparser
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

AQUI = Path(__file__).resolve().parent
RAIZ = AQUI.parent.parent


def llave():
    """Llave desechable solo para poder compilar."""
    h = AQUI / "ota_key.h"
    if not h.exists() or "OTA_KEY_MY_PRODUCT" not in h.read_text():
        pem = subprocess.run("openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 | openssl pkey -pubout", shell=True,
                             check=True, capture_output=True, text=True).stdout
        h.write_text(f'#pragma once\nstatic const char OTA_KEY_MI_PRODUCTO[] = R"PEM({pem})PEM";\n'
                     f'static const char OTA_KEY_MY_PRODUCT[] = R"PEM({pem})PEM";\n')


def revisar(env):
    """verifyRollbackLater debe ser la de la librería (T): si es la débil de Arduino (W), nunca habría regreso."""
    carpeta = AQUI / ".pio" / "build" / env
    contenido = (carpeta / "firmware.bin").read_bytes()
    if contenido[:1] != b"\xe9" or len(set(re.findall(rb"SUREOTA1\|(?:mi-producto\|placa|my-product\|board)-v1\|1\.0\.0\|", contenido))) != 1:
        return "la identidad no está en el .bin"
    if env.startswith("8266"):
        return None
    base = Path(os.environ.get("PLATFORMIO_CORE_DIR") or Path.home() / ".platformio")
    nms = sorted(base.glob("packages/toolchain-*/bin/*-nm")) + sorted(base.glob("packages/toolchain-*/*/bin/nm"))
    for nm in nms:
        r = subprocess.run([nm, carpeta / "firmware.elf"], capture_output=True, text=True)
        m = re.search(r" (\w) verifyRollbackLater$", r.stdout, re.M)
        if m:
            return None if m[1] == "T" else "verifyRollbackLater no es la de la librería"
    return "no se encontró verifyRollbackLater"


def proyecto_nuevo(placa):
    """El proyecto que crea «sureota.py new» debe compilar tal cual y poder firmarse."""
    with tempfile.TemporaryDirectory() as t:
        entorno = {**os.environ, "SUREOTA_KEYS": str(Path(t) / "llaves"), "SUREOTA_PASSWORD": "desechable"}
        cli = [sys.executable, str(RAIZ / "tools" / "sureota.py")]
        for orden, carpeta in ((cli + ["new", "demo", "--board", placa], t), (["pio", "run"], Path(t) / "demo"),
                               (cli + ["sign", f".pio/build/{placa}/firmware.bin", "--key", "demo"], Path(t) / "demo"),
                               (cli + ["verify", "--public-key", str(Path(t) / "llaves" / "demo.pub.pem")], Path(t) / "demo")):
            r = subprocess.run(orden, cwd=carpeta, env=entorno, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if r.returncode:
                print(f"MAL new {placa}: {' '.join(orden[-3:])}\n{r.stdout[-3000:]}")
                return 1
    print(f"OK  new {placa}", flush=True)
    return 0


def main():
    c = configparser.ConfigParser(interpolation=None)
    c.read(AQUI / "platformio.ini", encoding="utf-8")
    todos = [s[4:] for s in c.sections() if s.startswith("env:")]
    pedidos = [e for e in todos if not sys.argv[1:] or any(e.startswith(a) for a in sys.argv[1:])]
    if not pedidos:
        sys.exit("Opciones: " + " ".join(todos))
    llave()
    mal = 0
    for env in pedidos:
        ejemplos = [AQUI / "sin_wifi"] if env.endswith("-h2") else [RAIZ / "examples" / x for x in ("Minimal", "Full", "LocalPortal", "WithPanel", "NoSignature", "ButtonInstall", "HealthCheck", "FromSDCard")]
        for ej in ejemplos:
            r = subprocess.run(["pio", "run", "-d", str(AQUI), "-e", env], env={**os.environ, "SUREOTA_EJEMPLO": str(ej)},
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            problema = revisar(env) if r.returncode == 0 else "no compiló"
            avisos = sorted(set(re.findall(r"^.*(?:src/sureota|examples)/.*warning:.*$", r.stdout, re.M)))
            uso = re.search(r"Flash:.*?([\d.]+%)", r.stdout)
            print(f"{'MAL' if problema else 'OK '} {env:16} {ej.name:12} {uso[1] if uso else '':6} {problema or ''}", flush=True)
            for a in avisos:
                print("    ", a)
            if r.returncode:
                print("\n".join(l for l in r.stdout.splitlines() if "error" in l.lower() or "undefined" in l)[:3000])
                mal += 1
                break
            mal += bool(problema)
        shutil.rmtree(AQUI / ".pio" / "build" / env, ignore_errors=True)
    for env, placa in (("n2-esp32", "esp32dev"), ("n2-s3", "esp32-s3-devkitc-1"), ("n3-c6", "esp32-c6-devkitc-1"), ("8266-d1_mini", "d1_mini")):
        if env in pedidos:
            mal += proyecto_nuevo(placa)
    sys.exit(1 if mal else 0)


if __name__ == "__main__":
    main()
