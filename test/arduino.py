#!/usr/bin/env python3
"""Compila con arduino-cli, como lo hace Arduino IDE: python3 test/arduino.py esp32:esp32:esp32 [otra placa...]

Prueba los ejemplos y el recorrido completo de «sureota.py new --arduino»: compilar, firmar y verificar.
El núcleo de la placa ya debe estar instalado. ARDUINO_CLI puede indicar dónde está el programa.
"""
import concurrent.futures
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
ARDUINO = os.environ.get("ARDUINO_CLI") or shutil.which("arduino-cli") or sys.exit("Falta arduino-cli.")
CLI = [sys.executable, str(RAIZ / "tools" / "sureota.py")]


def correr(orden, cwd=None):
    r = subprocess.run([str(x) for x in orden], cwd=cwd, env=AMBIENTE, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    return r.returncode, r.stdout


def exigir(orden, cwd=None):
    codigo, salida = correr(orden, cwd)
    if codigo:
        sys.exit(f"MAL {' '.join(map(str, orden))}\n{salida[-3000:]}")


def compilar(placa, sketch):
    salida = T / "salida" / placa.replace(":", ".") / sketch.name
    codigo, texto = correr([ARDUINO, "compile", "-b", placa, "--library", RAIZ, "--build-path", f"{salida}-tmp", "--output-dir", salida, sketch])
    return codigo, texto, salida


def probar(placa, sketch):
    codigo, texto, salida = compilar(placa, sketch)
    if codigo:
        return f"no compiló\n{texto[-3000:]}"
    if sketch.name != "demo":
        return None
    publicar = T / f"publicar-{placa.replace(':', '.')}"
    firmar = CLI + ["sign", "--key", "demo", "--dir", publicar]
    for orden in (firmar + [salida / "demo.ino.bin"], CLI + ["verify", "--dir", publicar, "--public-key", T / "llaves" / "demo.pub.pem"]):
        codigo, texto = correr(orden)
        if codigo:
            return texto
    completa = salida / "demo.ino.merged.bin"
    if completa.exists() and "whole flash" not in correr(firmar + [completa])[1]:
        return "firmó el .merged.bin"
    return None


if __name__ == "__main__":
    placas = sys.argv[1:] or sys.exit(__doc__)
    with tempfile.TemporaryDirectory() as d:
        T = Path(d).resolve()
        AMBIENTE = {**os.environ, "SUREOTA_KEYS": str(T / "llaves"), "SUREOTA_PASSWORD": "desechable", "ARDUINO_DIRECTORIES_USER": str(T / "usuario")}
        exigir([ARDUINO, "lib", "install", "ArduinoJson"])
        exigir(CLI + ["new", "demo", "--arduino"], T)
        exigir(CLI + ["create-key", "my-product", "--out", T / "ota_key.h"])
        sketches = [T / "demo"]
        for e in ("Minimal", "Full", "LocalPortal", "WithPanel", "NoSignature", "ButtonInstall", "HealthCheck", "FromSDCard"):
            shutil.copytree(RAIZ / "examples" / e, T / e, ignore=shutil.ignore_patterns("ota_key.h"))
            sketches.append(T / e)
        if all(p.startswith("esp32:") for p in placas):
            exigir([ARDUINO, "lib", "install", "ESP Async WebServer", "Async TCP"])
            shutil.copytree(RAIZ / "examples" / "AsyncPortal", T / "AsyncPortal")
            sketches.append(T / "AsyncPortal")
        codigo, texto, _ = compilar(placas[0], T / "Minimal")
        mal = codigo == 0 or "ota_key.h is missing" not in texto
        print("MAL sin llave no avisa" if mal else "OK  sin llave avisa", flush=True)
        for s in sketches[1:]:
            shutil.copy(T / "ota_key.h", s)
        tareas = [(p, s) for p in placas for s in sketches]
        with concurrent.futures.ThreadPoolExecutor(2) as e:
            for (p, s), problema in zip(tareas, e.map(lambda x: probar(*x), tareas)):
                print(f"{'MAL' if problema else 'OK '} {p} {s.name} {problema or ''}", flush=True)
                mal += bool(problema)
    sys.exit(1 if mal else 0)
