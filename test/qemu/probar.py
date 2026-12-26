#!/usr/bin/env python3
"""Prueba el regreso automático con el arranque real del ESP32, en el emulador de Espressif.

  QEMU=/ruta/qemu-system-xtensa python3 test/qemu/probar.py      (descárgalo de github.com/espressif/qemu/releases)
"""
import concurrent.futures
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

AQUI = Path(__file__).resolve().parent
CLI = AQUI.parent.parent / "tools" / "sureota.py"
QEMU = os.environ.get("QEMU") or shutil.which("qemu-system-xtensa") or sys.exit(__doc__)
CORE = Path(os.environ.get("PLATFORMIO_CORE_DIR") or Path.home() / ".platformio")
BUILD = AQUI / ".pio" / "build" / "qemu"
ARCHIVOS = 0x290000  # partición «spiffs» de la tabla predeterminada de 4 MB


def compilar(version, modo, publica):
    (AQUI / "src" / "variante.h").write_text(
        f'#pragma once\n#define VERSION "{version}"\n#define MODO {modo}\nstatic const char LLAVE[] = R"PEM({publica})PEM";\n')
    r = subprocess.run(["pio", "run", "-d", str(AQUI)], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout[-3000:] + r.stderr[-2000:])
    return (BUILD / "firmware.bin").read_bytes()


def flash(app, manifiesto, nuevo):
    f = bytearray(b"\xff" * 0x400000)
    boot_app0 = (CORE / "packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin").read_bytes()
    for pos, d in ((0x1000, (BUILD / "bootloader.bin").read_bytes()), (0x8000, (BUILD / "partitions.bin").read_bytes()),
                   (0xe000, boot_app0), (0x10000, app), (ARCHIVOS, struct.pack("<II", len(manifiesto), len(nuevo)) + manifiesto + nuevo)):
        f[pos:pos + len(d)] = d
    assert len(f) == 0x400000
    return bytes(f)


def correr(ruta, hasta, segundos=240):
    """Enciende el equipo hasta ver `hasta` y luego le corta la luz."""
    p = subprocess.Popen([QEMU, "-nographic", "-machine", "esp32", "-drive", f"file={ruta},if=mtd,format=raw",
                          "-global", "driver=timer.esp32.timg,property=wdt_disable,value=true"],
                         stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    reloj = threading.Timer(segundos, p.kill)
    reloj.start()
    salida = []
    for l in p.stdout:
        l = l.decode(errors="replace").strip()
        salida.append(l)
        if re.search(hasta, l):
            break
    time.sleep(1)
    reloj.cancel()
    p.kill()
    p.wait()
    return [l for l in salida if re.match(r"ARRANQUE|OFERTA|INSTALAR|CONFIRMADA|REGRESO|abort\(\)", l)], salida


def main():
    if "esp32" not in subprocess.run([QEMU, "-machine", "help"], capture_output=True, text=True).stdout:
        sys.exit(f"{QEMU} no emula el ESP32. Usa el de Espressif:\n{__doc__}")
    with tempfile.TemporaryDirectory() as d:
        t = Path(d)
        amb = {**os.environ, "SUREOTA_LLAVES": str(t / "k"), "SUREOTA_CLAVE": "solo-para-pruebas"}
        cli = lambda *a: subprocess.run([sys.executable, str(CLI), *map(str, a)], check=True, env=amb, stdout=subprocess.DEVNULL)
        cli("crear-llave", "k")
        publica = (t / "k" / "k.pub.pem").read_text()
        base = compilar("1.0.0", 0, publica)
        casos = {}
        for nombre, modo in (("buena", 0), ("revienta", 1), ("trabada", 2), ("enferma", 3), ("mal_configurada", 4)):
            nuevo = compilar("1.1.0", modo, publica)
            (t / f"{nombre}.bin").write_bytes(nuevo)
            cli("firmar", t / f"{nombre}.bin", "--llave", "k", "--publicar", t / nombre)
            casos[nombre] = flash(base, (t / nombre / "manifest.json").read_bytes(), nuevo)
        malo = bytearray(casos["buena"])
        malo[ARCHIVOS + 300000] ^= 1
        casos["alterada"], casos["corte"] = bytes(malo), casos["buena"]

        def uno(nombre):
            ruta = t / f"{nombre}.flash"
            ruta.write_bytes(casos[nombre])
            if nombre == "buena":
                a, todo = correr(ruta, "^CONFIRMADA")
                b, _ = correr(ruta, "^ARRANQUE")
                ok = a[-2:] == ["ARRANQUE 1.1.0 prueba=1 inicio=ok", "CONFIRMADA"] and b == ["ARRANQUE 1.1.0 prueba=0 inicio=ok"]
            elif nombre == "alterada":
                a, todo = correr(ruta, "^INSTALAR")
                b, _ = correr(ruta, "^ARRANQUE")
                ok = a[-1] == "INSTALAR huella" and b == ["ARRANQUE 1.0.0 prueba=0 inicio=ok"]
            elif nombre == "corte":
                a, todo = correr(ruta, "^ARRANQUE 1.1.0")  # se va la luz antes de confirmarse
                b, _ = correr(ruta, "^CONFIRMADA")
                ok = a[-1].startswith("ARRANQUE 1.1.0 prueba=1") and b[:2] == ["ARRANQUE 1.0.0 prueba=0 inicio=ok", "REGRESO"] and b[-1] == "CONFIRMADA"
            else:
                a, todo = correr(ruta, "^OFERTA version_bloqueada")
                b = []
                ok = (sum(x.startswith("ARRANQUE 1.1.0") for x in a) == 3 and a.count("REGRESO") == 3 and
                      a[-1] == "OFERTA version_bloqueada" and "CONFIRMADA" not in a)
            return nombre, ok, a + ["(corte de luz)"] + b, todo

        mal = 0
        with concurrent.futures.ThreadPoolExecutor(4) as e:
            for nombre, ok, pasos, todo in e.map(uno, casos):
                print("OK " if ok else "MAL", nombre)
                if not ok or "-v" in sys.argv:
                    print("   ", "\n    ".join(pasos))
                if not ok:
                    print("    ---\n   ", "\n    ".join(todo[-25:]))
                mal += not ok
        (AQUI / "src" / "variante.h").unlink()
        sys.exit(1 if mal else 0)


if __name__ == "__main__":
    main()
