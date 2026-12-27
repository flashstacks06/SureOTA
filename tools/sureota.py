#!/usr/bin/env python3
"""SureOTA: creates keys, signs versions and builds the folder you publish. Needs only Python 3.8+ and openssl.

  sureota.py new NAME [--board esp32dev]    complete PlatformIO project, ready to flash (start here)
  sureota.py new NAME --arduino             the same, as an Arduino IDE sketch
  sureota.py new NAME --unsigned            without signing keys (see docs/en/SECURITY.md)
  sureota.py send                           inside the project: compile, publish and serve, in one step
  sureota.py create-key NAME [--out src/ota_key.h]
  sureota.py sign FIRMWARE.bin --key NAME [--rollout 100] [--channel stable] [--dir publish] ...
  sureota.py sign FIRMWARE.bin --unsigned   publish without a signature (only for devices with allowUnsigned)
  sureota.py sign FILES.bin --key NAME --fs --product P --hardware H --version 1.2.3
  sureota.py rollout 1.2.3 25           change the percentage of devices that get it (does not need the key)
  sureota.py withdraw 1.2.3             stop offering a version
  sureota.py verify --public-key key.pub.pem
  sureota.py upload --panel https://... upload what is missing to SureOTA Pro (token in SUREOTA_TOKEN)
  sureota.py serve                      test server on this computer

Private keys stay in ~/.sureota, encrypted with a password. openssl asks for the password: this program never sees it.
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
import socket
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request
from pathlib import Path

PREFIJO = b"sureota-v1\n"  # igual que SIGNATURE_PREFIX en src/sureota/crypto.h


def entorno(nuevo, anterior):
    """Nombre de la variable que está puesta; también valen los nombres en español de la 0.1.0."""
    return next((n for n in (nuevo, anterior) if os.environ.get(n)), None)


CLAVE = entorno("SUREOTA_PASSWORD", "SUREOTA_CLAVE")
CARPETA = Path(os.environ.get(entorno("SUREOTA_KEYS", "SUREOTA_LLAVES") or "") or Path.home() / ".sureota")
NOMBRE = re.compile(r"[A-Za-z0-9._-]{1,32}\Z")
VERSION = re.compile(r"\d{1,5}\.\d{1,5}\.\d{1,5}\Z", re.A)
IDENTIDAD = re.compile(rb"SUREOTA1\|([A-Za-z0-9._-]{1,32})\|([A-Za-z0-9._-]{1,32})\|(\d{1,5}\.\d{1,5}\.\d{1,5})\|")
MAX_MANIFIESTO = 16384  # igual que maxManifestBytes


def error(texto):
    sys.exit(f"Error: {texto}")


def es_pico(contenido):
    """.bin de RP2040 (segunda etapa de arranque con su CRC) o de RP2350 (marca de imagen). Un firmware de ESP empieza con 0xE9."""
    if len(contenido) <= 0x3000 or contenido[:1] == b"\xe9":
        return False
    crc = 0xffffffff
    for byte in contenido[:252]:
        crc ^= byte << 24
        for _ in range(8):
            crc = ((crc << 1) ^ (0x04c11db7 if crc & 0x80000000 else 0)) & 0xffffffff
    return crc == int.from_bytes(contenido[252:256], "little") or b"\xd3\xde\xff\xff" in contenido[:512]


def openssl(*args, **kw):
    programa = shutil.which("openssl")
    if not programa:
        error("openssl is missing.")
    if CLAVE:
        kw.setdefault("stdin", subprocess.DEVNULL)  # openssl falla si la entrada es un socket (pasa en algunos CI)
    return subprocess.run([programa, *map(str, args)], **kw)


def clave(opcion):
    """Para automatizar: la contraseña puede venir en la variable SUREOTA_PASSWORD."""
    return [opcion, f"env:{CLAVE}"] if CLAVE else []


def escribir(ruta, texto):
    """Reemplaza el archivo de una vez: un equipo nunca descarga un manifiesto a medias."""
    ruta.parent.mkdir(parents=True, exist_ok=True)
    temporal = ruta.with_name(ruta.name + ".nuevo")
    temporal.write_text(texto, encoding="utf-8")
    os.replace(temporal, ruta)


def rutas_llave(nombre):
    if not NOMBRE.match(nombre):
        error(f"invalid key name: {nombre}")
    return CARPETA / f"{nombre}.pem", CARPETA / f"{nombre}.pub.pem"


# ---- Llaves ----------------------------------------------------------------------------------------------------------

def macro(nombre):
    return "OTA_KEY_" + re.sub(r"\W", "_", nombre).upper()


def cabecera(nombre):
    return ("// PUBLIC key: not a secret. Devices only accept versions signed with its private pair.\n"
            f'#pragma once\nstatic const char {macro(nombre)}[] = R"PEM({rutas_llave(nombre)[1].read_text()})PEM";\n')


def crear_llave(a):
    salida = Path(a.salida) if a.salida else None
    if salida and salida.exists():
        error(f"{salida} already exists. Changing the key of devices already in the field would leave them without updates "
              "(see \"Rotate keys\" in docs/en/RECIPES.md).")
    # Con --out, una llave que ya existe (por ejemplo la de `new`) solo se copia a la cabecera.
    if not (salida and all(r.exists() for r in rutas_llave(a.nombre))):
        generar_llave(a.nombre)
    if salida:
        escribir(salida, cabecera(a.nombre))
        print(f"Public, for C++ ({macro(a.nombre)}): {salida}")


def generar_llave(nombre):
    privada, publica = rutas_llave(nombre)
    if privada.exists():
        error(f"{privada} already exists.")
    CARPETA.mkdir(mode=0o700, parents=True, exist_ok=True)
    if not CLAVE:
        print("Choose a password for the key (it is not shown as you type).")
    temporal = privada.with_suffix(".nueva")
    temporal.unlink(missing_ok=True)
    anterior = os.umask(0o077)
    try:
        r = openssl("genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:P-256", "-pkeyopt",
                    "ec_param_enc:named_curve", "-aes-256-cbc", *clave("-pass"), "-out", temporal)
        if r.returncode or not temporal.exists() or b"ENCRYPTED" not in temporal.read_bytes():
            temporal.unlink(missing_ok=True)
            error("the key was not created.")
        print("Type it again to extract the public key." if not clave("-pass") else "")
        r = openssl("pkey", "-in", temporal, *clave("-passin"), "-pubout", stdout=subprocess.PIPE)
        if r.returncode:
            temporal.unlink(missing_ok=True)
            error("could not read the key. Try again.")
    finally:
        os.umask(anterior)
    publica.write_bytes(r.stdout)
    temporal.rename(privada)
    print(f"Private: {privada}\nPublic: {publica}\n"
          "Keep a copy of the private key outside this computer: if you lose it, you can no longer update your devices.")


# ---- Proyecto nuevo --------------------------------------------------------------------------------------------------

PIOARDUINO = "https://github.com/pioarduino/platform-espressif32/releases/download/{0}/platform-espressif32.zip"
# Todas las placas de espressif8266: por el nombre no se distinguen (nodemcu es ESP8266, nodemcu-32s es ESP32).
ESP8266 = """
agruminolemon d1 d1_mini d1_mini_lite d1_mini_pro d1_wroom_02 eduinowifi esp01 esp01_1m esp07 esp07s esp12e esp210
esp8285 esp_wroom_02 espduino espectro espino espinotee espmxdevkit espresso_lite_v1 espresso_lite_v2 gen4iod
heltec_wifi_kit_8 huzzah inventone modwifi nodemcu nodemcuv2 oak phoenix_v1 phoenix_v2 sonoff_basic sonoff_s20
sonoff_sv sonoff_th sparkfunBlynk thing thingdev wifi_slot wifiduino wifinfo wio_link wio_node xinabox_cw01
""".split()
# La Pico y la Pico 2 sin W no tienen Wi-Fi. El tamaño de LittleFS reparte la flash para que la versión nueva quepa dos veces.
# «iLabs Hearth» viene con el núcleo y trae un Preferences.h: PlatformIO lo compilaría por los includes del ESP32 y falla.
PICO = ("https://github.com/maxgerhardt/platform-raspberrypi.git\nboard_build.core = earlephilhower\n"
        "board_build.filesystem_size = {0}\nlib_ignore = iLabs Hearth")
PLATAFORMAS = (  # el PlatformIO oficial no trae los chips más nuevos
    (r"^rpipicow$", PICO.format("1m")),
    (r"^rpipico2w$", PICO.format("2m")),
    (r"esp32-?_?s31", PIOARDUINO.format("61.04.00") + "\nboard_build.partitions = min_spiffs.csv"),
    (r"esp32-?_?(c5|c6|p4)|(_|nano|tiny)c6$", PIOARDUINO.format("55.03.313") + "\nboard_build.partitions = min_spiffs.csv"),
    (r"", "espressif32"),
)

INI = """\
[env:@BOARD@]
platform = @PLATFORM@
board = @BOARD@
framework = arduino
monitor_speed = 115200
lib_deps =
  bblanchon/ArduinoJson@^7.2.0
  symlink://@LIB@
"""

PRINCIPAL = """\
#include <Arduino.h>
#include <SureOTA.h>
#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#else
#include <WiFi.h>
#endif
@INCLUDE_KEY@#include "wifi_config.h"

SureOTA ota;

static const char* eventName(sureota::Event e) {
  switch (e) {
    case sureota::Event::Available: return "new version available";
    case sureota::Event::NoUpdate: return "nothing to install";
    case sureota::Event::Installing: return "installing";
    case sureota::Event::Installed: return "installed, restarting";
    case sureota::Event::Failed: return "failed";
    case sureota::Event::Confirmed: return "confirmed: the new version works";
    case sureota::Event::Reverted: return "the new version failed, back to the previous one";
  }
  return "?";
}

void setup() {
  Serial.begin(115200);
#if defined(ESP8266)
  LittleFS.begin();  // SureOTA keeps its state here
#endif
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  SureOTAConfig c;
  c.identity = SUREOTA_ID("@NAME@", "@HARDWARE@", "1.0.0");  // product, board, version: raise the version for each update
  @TRUST@
  c.manifestUrl = "http://@IP@:8000/manifest.json";  // this computer
  c.allowInsecure = true;  // ONLY for testing on your network. For real devices: https:// and c.caCert
  c.checkEveryMs = 30000;  // for testing; the default is 6 hours
  c.onEvent = [](sureota::Event e, sureota::Error err) { Serial.printf("OTA: %s (%s)\\n", eventName(e), sureota::errorText(err)); };
  sureota::Error e = ota.begin(c);
  Serial.printf("\\nVersion %s, start: %s\\n", ota.version().c_str(), sureota::errorText(e));
}

void loop() {
  if (WiFi.status() == WL_CONNECTED || ota.onTrial()) ota.handle();
  // Your code here. Avoid long delay() calls.
}
"""

WIFI = """\
// For testing only, and not committed (.gitignore). The password ends up inside the .bin: before selling devices,
// let each customer enter their own Wi-Fi (for example with WiFiManager).
#pragma once
#define WIFI_SSID @SSID@
#define WIFI_PASSWORD @PASSWORD@
"""


def ip_local():
    """Dirección de esta computadora en su red. No manda nada: solo pregunta por qué conexión saldría."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            s.connect(("192.0.2.1", 9))
            return s.getsockname()[0]
        except OSError:
            return None


def nuevo(a):
    carpeta, placa = Path(a.nombre), a.board or ("board-v1" if a.arduino else "esp32dev")
    privada, publica = rutas_llave(a.nombre)
    if a.arduino and not re.match(r"[A-Za-z0-9_]([A-Za-z0-9._-]*[A-Za-z0-9_-])?\Z", a.nombre):
        error("an Arduino sketch name must start with a letter, a number or _ and cannot end with a dot.")
    if not re.match(r"[A-Za-z0-9._-]{1,64}\Z", placa):
        error(f"invalid board: {placa}")
    if re.search(r"esp32-?_?h2", placa, re.I):
        error("the ESP32-H2 has no Wi-Fi. See \"SD, MQTT, BLE\" in docs/en/RECIPES.md.")
    if placa in ("rpipico", "rpipico2"):
        error(f"the {placa} has no Wi-Fi: use {placa}w if your board is a W. See \"SD, MQTT, BLE\" in docs/en/RECIPES.md.")
    pico = placa in ("rpipicow", "rpipico2w")
    if carpeta.exists():
        error(f"{carpeta} already exists.")
    if a.sin_firma:
        rutas_llave(a.nombre)  # valida el nombre
        print("UNSIGNED project: whoever controls the server or your network can install any firmware on the board.")
    elif privada.exists() and publica.exists():
        print(f"Using your existing key '{a.nombre}'.")
    else:
        generar_llave(a.nombre)
    red, contrasena = "YOUR_NETWORK", "YOUR_PASSWORD"
    preguntar = sys.stdin.isatty()
    if preguntar:
        red = input("\nWi-Fi network for the board (2.4 GHz): ").strip() or red
        contrasena = getpass.getpass("Wi-Fi password (not shown): ")
    ip = ip_local()
    datos = {"@NAME@": a.nombre, "@BOARD@": placa, "@HARDWARE@": placa[:32], "@IP@": ip or "YOUR_COMPUTER_IP",
             "@LIB@": Path(__file__).resolve().parent.parent.as_posix(),
             "@PLATFORM@": "espressif8266" if placa in ESP8266 else next(p for patron, p in PLATAFORMAS if re.search(patron, placa, re.I)),
             "@INCLUDE_KEY@": "" if a.sin_firma else '#include "ota_key.h"\n',
             "@TRUST@": "c.allowUnsigned = true;  // NO signature check: anyone who controls the server can install firmware"
                        if a.sin_firma else f"c.keys = {{{macro(a.nombre)}}};",
             "@SSID@": json.dumps(red, ensure_ascii=False), "@PASSWORD@": json.dumps(contrasena, ensure_ascii=False)}

    def llenar(texto):
        return re.sub("|".join(datos), lambda m: datos[m[0]], texto)

    # Arduino IDE exige que el .ino se llame como su carpeta y que lo demás esté a su lado.
    codigo = carpeta if a.arduino else carpeta / "src"
    principal = codigo / (f"{a.nombre}.ino" if a.arduino else "main.cpp")
    if a.arduino:
        escribir(carpeta / ".gitignore", "build/\npublish/\nwifi_config.h\n")
    else:
        escribir(carpeta / "platformio.ini", llenar(INI))
        escribir(carpeta / ".gitignore", ".pio/\npublish/\nsrc/wifi_config.h\n")
    if not a.sin_firma:
        escribir(codigo / "ota_key.h", cabecera(a.nombre))
    escribir(codigo / "wifi_config.h", llenar(WIFI))
    texto = llenar(PRINCIPAL)
    if pico:  # LittleFS guarda el estado y la versión que se va a instalar: se monta siempre
        texto = texto.replace("#if defined(ESP8266)\n#include <ESP8266WiFi.h>\n#include <LittleFS.h>\n#else\n#include <WiFi.h>\n#endif\n",
                              "#include <LittleFS.h>\n#include <WiFi.h>\n")
        texto = texto.replace("#if defined(ESP8266)\n  LittleFS.begin();  // SureOTA keeps its state here\n#endif\n",
                              "  LittleFS.begin();  // SureOTA keeps its state and the next version here\n")
    escribir(principal, texto)
    yo = Path(__file__).resolve()
    yo = ("python" if os.name == "nt" else "python3") + (f' "{yo}"' if " " in str(yo) else f" {yo}")
    falta = ([] if preguntar else [f"your Wi-Fi in {(codigo / 'wifi_config.h').relative_to(carpeta)}"]) + ([] if ip else [f"this computer's address in {principal.relative_to(carpeta)}"])
    print(f"\nProject created in {carpeta}/" + (f"\nBefore flashing, put {' and '.join(falta)}." if falta else ""))
    final = ("The board updates itself over Wi-Fi within a minute. It must be on the same network as this computer"
             + (f" ({ip})." if ip else "."))
    particiones = ("Pico: in Tools > Flash Size choose one with a file system (FS) twice the size of your sketch." if pico
                   else 'ESP32: in Tools > Partition Scheme choose one with OTA (not "Huge APP" nor "No OTA").')
    if a.arduino:
        print(f"""
1. In the Arduino IDE open {principal.resolve()}, choose your board and port, and press Upload (by cable, once).
   {particiones}
   Leave the Serial Monitor open at 115200.

2. Publish an update. Change "1.0.0" to "1.1.0" in the sketch, choose Sketch > Export Compiled Binary and then, in a terminal
     cd {carpeta}
     {yo} send

{final}""")
        return
    print(f"""
1. Flash the board by cable (once) and leave the monitor open:
     cd {carpeta}
     pio run -t upload -t monitor

2. In another terminal, publish an update. Change "1.0.0" to "1.1.0" in src/main.cpp and then:
     cd {carpeta}
     {yo} send

{final}""")


# ---- Publicar en un paso ----------------------------------------------------------------------------------------------

def compilado():
    """El firmware del proyecto de la carpeta actual. Con PlatformIO lo compila; con Arduino usa el exportado."""
    if Path("platformio.ini").is_file():
        pio = shutil.which("pio") or shutil.which("platformio")
        if not pio:
            error("PlatformIO (pio) is missing.")
        if subprocess.run([pio, "run"]).returncode:
            error("the project did not compile.")
        hallados = sorted(Path(".pio/build").glob("*/firmware.bin"))
    else:
        hallados = sorted(Path("build").glob("*/*.ino.bin"))
    if not hallados:
        error("no compiled firmware here. Run this inside your project folder (Arduino IDE: first Sketch > Export Compiled Binary).")
    if len(hallados) > 1:
        error("there are several builds:\n  " + "\n  ".join(map(str, hallados)) + "\nChoose one: send FILE.bin")
    return hallados[0]


def llaves_en(contenido):
    """Llaves públicas que lleva dentro el .bin: el PEM completo, no solo el encabezado que mbedTLS deja en cualquiera."""
    pem = rb"-----BEGIN PUBLIC KEY-----[A-Za-z0-9+/=\s]{80,}?-----END PUBLIC KEY-----"
    return {b"".join(x.split()) for x in re.findall(pem, contenido)}


def enviar(a):
    origen = Path(a.bin) if a.bin else compilado()
    if not origen.is_file():
        error(f"{origen} does not exist.")
    dentro = llaves_en(origen.read_bytes())
    llaves = sorted(p.name[:-len(".pub.pem")] for p in CARPETA.glob("*.pub.pem")
                    if b"".join(p.read_bytes().split()) in dentro and (CARPETA / (p.name[:-len(".pub.pem")] + ".pem")).exists())
    if dentro and not llaves:
        error(f"the firmware has a public key and its private key is not in {CARPETA}. Nothing was published.")
    if len(llaves) > 1:
        error(f"the firmware trusts several of your keys ({', '.join(llaves)}). Use sign --key, which lets you choose.")
    a.bin, a.llave, a.sin_firma = str(origen), llaves, not llaves
    a.producto = a.hardware = a.version = a.desde = None
    a.archivos = a.llave_saliente = False
    a.notas, a.url_base = "", ""
    firmar(a)
    if not a.no_servir:
        a.red = True
        servir(a)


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
        error(f"there is no key '{nombre}' in {CARPETA}.")
    with tempfile.TemporaryDirectory() as d:
        m, f = Path(d, "m"), Path(d, "f")
        m.write_bytes(PREFIJO + datos)
        if not clave("-passin"):
            print(f"Password for key '{nombre}':")
        if openssl("dgst", "-sha256", "-sign", privada, *clave("-passin"), "-out", f, m).returncode:
            error("could not sign (wrong password?).")
        firma = f.read_bytes()
    if not firma_ok(publica, datos, firma):
        error("the signature does not match the stored public key.")
    return base64.b64encode(firma).decode()


# ---- Manifiesto ------------------------------------------------------------------------------------------------------

def leer_manifiesto(carpeta, obligatorio=True):
    ruta = Path(carpeta) / "manifest.json"
    if not ruta.exists():
        if obligatorio:
            error(f"{ruta} does not exist.")
        return {"sureota": 1, "packages": []}
    m = json.loads(ruta.read_text(encoding="utf-8"))
    if m.get("sureota") != 1:
        error(f"{ruta} is not a SureOTA manifest.")
    return m


def guardar_manifiesto(carpeta, m):
    texto = json.dumps(m, indent=1) + "\n"
    if len(texto) > MAX_MANIFIESTO:
        error(f"the manifest is {len(texto)} bytes and devices accept {MAX_MANIFIESTO}. Withdraw old versions.")
    escribir(Path(carpeta) / "manifest.json", texto)


def datos_de(paquete):
    return json.loads(base64.b64decode(paquete["payload"]))


def destino(d):
    return tuple(d[k] for k in ("product", "hardware", "channel", "image", "version"))


def porcentaje_ok(texto):
    n = int(texto)
    if not 0 <= n <= 100:
        raise argparse.ArgumentTypeError("must be between 0 and 100")
    return n


def firmar(a):
    origen = Path(a.bin)
    contenido = origen.read_bytes() if origen.is_file() else error(f"{origen} does not exist.")
    producto, hardware, version = a.producto, a.hardware, a.version
    if bool(a.llave) == a.sin_firma:
        error("choose --key NAME to sign, or --unsigned to publish without a signature (not both).")
    a.llave = a.llave or []
    if a.sin_firma and not a.archivos and llaves_en(contenido):
        error("this firmware has a public key: it rejects unsigned versions and would roll back. Sign it with --key.")
    if a.archivos:
        if not (producto and hardware and version):
            error("--fs requires --product, --hardware and --version.")
    else:
        if contenido[:4] == b"UF2\n":
            error("this is a .uf2, only for copying to a Pico by USB. Sign the .bin (PlatformIO: .pio/build/BOARD/firmware.bin; "
                  "Arduino IDE: the one that ends in .ino.bin).")
        # Tabla de particiones en 0x8000: es la flash completa (.merged.bin). En C3, S3 y otros también empieza con 0xE9.
        if contenido[0x8000:0x8002] == contenido[0x8020:0x8022] == b"\xaa\x50":
            error("this is the image of the whole flash (.merged.bin), only for flashing by cable. Sign the one that ends in .ino.bin.")
        if contenido[:1] != b"\xe9" and not es_pico(contenido):
            error("this is not ESP32/ESP8266 or Raspberry Pi Pico firmware. For a file system image (LittleFS/SPIFFS) use --fs.")
        ids = set(IDENTIDAD.findall(contenido))
        if len(ids) != 1:
            error("the .bin must have a single identity. Use SUREOTA_ID(...) in the configuration and compile again.")
        leido = [x.decode() for x in ids.pop()]
        for pedido, real in zip((producto, hardware, version), leido):
            if pedido and pedido != real:
                error(f"the .bin says '{real}', not '{pedido}'.")
        producto, hardware, version = leido
        # Una versión sin la llave con la que se firma ya no podría recibir la siguiente.
        sin = [n for n in a.llave if "".join(rutas_llave(n)[1].read_text().split()).encode() not in b"".join(contenido.split())] \
            if all(rutas_llave(n)[1].exists() for n in a.llave) else []
        if len(sin) == len(a.llave) and sin:
            error("the .bin does not contain any of the keys you are signing with: once installed it could not verify "
                  "anything and would roll back. Also sign it with a key it trusts.")
        if sin and not a.llave_saliente:
            error(f"the .bin does not contain the public key '{', '.join(sin)}': once installed it would reject whatever you "
                  "sign with it. If this is intended (key rotation), add --outgoing-key.")
    for nombre, valor, patron in (("product", producto, NOMBRE), ("hardware", hardware, NOMBRE), ("channel", a.canal, NOMBRE),
                                  ("version", version, VERSION)):
        if not patron.match(valor):
            error(f"invalid {nombre}: {valor}")
    if a.desde and not VERSION.match(a.desde):
        error(f"invalid version: {a.desde}")
    if len(a.notas.encode()) > 500:
        error("notes can be up to 500 bytes.")
    if len(set(a.llave)) != len(a.llave) or len(a.llave) > 4:
        error("use 1 to 4 different keys.")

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
            error(f"version {version} was already published with different content. Raise the version number.")
    datos = json.dumps(d, separators=(",", ":"), ensure_ascii=False).encode()
    firmas = [hacer_firma(n, datos) for n in a.llave]
    archivo = f"{producto}-{hardware}-{a.canal}-{d['image']}-{version}.bin"
    carpeta.mkdir(parents=True, exist_ok=True)
    (carpeta / archivo).write_bytes(contenido)
    m["packages"] = otros + [{"payload": base64.b64encode(datos).decode(), "signatures": firmas,
                              "url": (a.url_base.rstrip("/") + "/" if a.url_base else "") + archivo, "rollout": a.porcentaje}]
    guardar_manifiesto(carpeta, m)  # al final: nunca anuncia un .bin que todavía no está
    print(f"{'Published UNSIGNED' if a.sin_firma else 'Signed'} {producto}/{hardware} {version} (channel {a.canal}, {a.porcentaje}% of devices).\n"
          f"Upload the {carpeta}/ folder to your server: the .bin files first and manifest.json last.")


def elegir(m, a):
    elegidos = [p for p in m["packages"] if all(
        not quiere or datos_de(p)[k] == quiere
        for k, quiere in (("version", a.version), ("product", a.producto), ("hardware", a.hardware), ("channel", a.canal)))]
    if not elegidos:
        error("no package matches.")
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
        print("Withdrawn: {}/{} {} {} {}".format(*destino(datos_de(p))))
    m["packages"] = [p for p in m["packages"] if p not in fuera]
    guardar_manifiesto(a.publicar, m)
    print("The .bin files were not deleted.")


def verificar(a):
    m = leer_manifiesto(a.publicar)
    malos = 0
    a.publica = a.publica or []
    for p in m["packages"]:
        datos = base64.b64decode(p["payload"])
        d = json.loads(datos)
        buenas = sum(any(firma_ok(k, datos, base64.b64decode(f)) for f in p["signatures"]) for k in a.publica)
        archivo = Path(a.publicar) / p["url"].rsplit("/", 1)[-1]
        contenido = archivo.read_bytes() if archivo.is_file() else b""
        # Sin llave pública solo se puede comprobar el archivo, y solo de lo que no va firmado.
        firmas_bien = buenas == len(a.publica) if a.publica else not p["signatures"]
        ok = firmas_bien and len(contenido) == d["size"] and hashlib.sha256(contenido).hexdigest() == d["sha256"]
        malos += not ok
        print("BAD " if not ok else "OK  " if a.publica else "UNSIGNED (file matches) ", "{}/{} {} {} {}".format(*destino(d)), f"{p.get('rollout', 100)}%")
    if malos or not m["packages"]:
        sys.exit(1)


class SinRedirigir(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a):
        return None  # el acceso no se manda a otro servidor


def subir(a):
    panel = a.panel.rstrip("/")
    if not re.match(r"https://|http://(localhost|127\.0\.0\.1)(:|$)", panel):
        error("the panel address must be https://")
    acceso = os.environ.get(entorno("SUREOTA_TOKEN", "SUREOTA_ACCESO") or "") or getpass.getpass("Panel access token (created in the panel, under account): ")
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
                texto = f"the panel answered {e.code}"
            error(texto)
        except OSError as e:
            error(f"could not connect to the panel: {e}")

    for p in elegir(leer_manifiesto(a.publicar), a):
        nombre = "{}/{} {} {} {}".format(*destino(datos_de(p)))
        archivo = Path(a.publicar) / p["url"].rsplit("/", 1)[-1]
        if not archivo.is_file():
            error(f"{archivo} is missing")
        r = pedir("POST", "/api/releases", json.dumps({k: p[k] for k in ("payload", "signatures", "rollout")}).encode(), "application/json")
        if r["ready"]:
            print("Already there:", nombre)
            continue
        pedir("PUT", f"/api/releases/{r['id']}/bin", archivo.read_bytes(), "application/octet-stream")
        print("Uploaded:", nombre, f"{p['rollout']}%")
    print("From now on, change the percentage in the panel.")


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
    try:
        servidor = http.server.ThreadingHTTPServer((host, a.puerto), lambda *x: Servidor(*x, directory=str(a.publicar)))
    except OSError as e:
        error(f"port {a.puerto} is not available ({e.strerror}). What you published is saved; if an earlier serve or send "
              "from this folder is still running, it is already serving it.")
    with servidor as s:
        print(f"http://{(ip_local() or host) if a.red else host}:{s.server_address[1]}/manifest.json  (for testing only; Ctrl+C to stop)", flush=True)
        try:
            s.serve_forever()
        except KeyboardInterrupt:
            pass


# Nombres en español de la 0.1.0. Siguen funcionando.
ORDENES = {"crear-llave": "create-key", "firmar": "sign", "porcentaje": "rollout", "retirar": "withdraw", "verificar": "verify",
           "subir": "upload", "servir": "serve", "enviar": "send"}
OPCIONES = {"--salida": "--out", "--llave": "--key", "--archivos": "--fs", "--producto": "--product", "--canal": "--channel",
            "--desde": "--min-from", "--notas": "--notes", "--porcentaje": "--rollout", "--llave-saliente": "--outgoing-key",
            "--publicar": "--dir", "--publica": "--public-key", "--puerto": "--port", "--red": "--lan", "--sin-firma": "--unsigned"}


def en_ingles(args):
    salida = [ORDENES.get(x, x) for x in args[:1]]
    for x in args[1:]:
        opcion, igual, valor = x.partition("=")
        salida.append(OPCIONES.get(opcion, opcion) + igual + valor)
    return salida


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest="orden", required=True, metavar="COMMAND")
    destinos = (("--product", "producto"), ("--hardware", "hardware"), ("--channel", "canal"))

    c = s.add_parser("new", help="complete project, ready to flash")
    c.add_argument("nombre", metavar="NAME", help="product name; also the folder and the key")
    c.add_argument("--board", help="PlatformIO board id, e.g. esp32-s3-devkitc-1, esp32-c3-devkitm-1, d1_mini, rpipicow, rpipico2w (default: esp32dev). "
                   "With --arduino it is only the name that identifies your hardware (default: board-v1); "
                   "pass rpipicow or rpipico2w to get a sketch for the Pico")
    c.add_argument("--arduino", action="store_true", help="create an Arduino IDE sketch instead of a PlatformIO project")
    c.add_argument("--unsigned", dest="sin_firma", action="store_true", help="no signing keys: the board installs without checking who published")
    c.set_defaults(f=nuevo)

    c = s.add_parser("create-key")
    c.add_argument("nombre", metavar="NAME")
    c.add_argument("--out", dest="salida", metavar="FILE.h", help="C++ header with the public key")
    c.set_defaults(f=crear_llave)

    c = s.add_parser("sign")
    c.add_argument("bin", metavar="FILE.bin")
    c.add_argument("--key", dest="llave", metavar="NAME", action="append", help="can be repeated")
    c.add_argument("--unsigned", dest="sin_firma", action="store_true", help="publish without a signature")
    c.add_argument("--fs", dest="archivos", action="store_true", help="it is a LittleFS/SPIFFS image")
    c.add_argument("--product", dest="producto", metavar="NAME")
    c.add_argument("--hardware", metavar="NAME")
    c.add_argument("--version", metavar="N.N.N")
    c.add_argument("--channel", dest="canal", metavar="NAME", default="stable")
    c.add_argument("--min-from", dest="desde", metavar="N.N.N", help="minimum firmware version the device must have")
    c.add_argument("--notes", dest="notas", metavar="TEXT", default="")
    c.add_argument("--rollout", dest="porcentaje", metavar="PERCENT", type=porcentaje_ok, default=100, help="percentage of devices that get it")
    c.add_argument("--url-base", metavar="URL", default="", help="if the .bin files are not next to the manifest")
    c.add_argument("--outgoing-key", dest="llave_saliente", action="store_true", help="the new .bin no longer trusts one of the signing keys")
    c.set_defaults(f=firmar)

    for nombre, f in (("rollout", porcentaje), ("withdraw", retirar)):
        c = s.add_parser(nombre)
        c.add_argument("version", metavar="VERSION")
        if f is porcentaje:
            c.add_argument("valor", metavar="PERCENT", type=porcentaje_ok)
        for x, d in destinos:
            c.add_argument(x, dest=d, metavar="NAME")
        c.set_defaults(f=f)

    c = s.add_parser("verify")
    c.add_argument("--public-key", dest="publica", metavar="FILE", action="append", help="omit it only for unsigned versions")
    c.set_defaults(f=verificar)

    c = s.add_parser("upload")
    c.add_argument("--panel", metavar="URL", required=True)
    c.add_argument("--version", metavar="N.N.N")
    for x, d in destinos:
        c.add_argument(x, dest=d, metavar="NAME")
    c.set_defaults(f=subir)

    c = s.add_parser("send", help="compile, publish and serve, inside the project folder")
    c.add_argument("bin", metavar="FILE.bin", nargs="?", help="default: the project's build")
    c.add_argument("--channel", dest="canal", metavar="NAME", default="stable")
    c.add_argument("--rollout", dest="porcentaje", metavar="PERCENT", type=porcentaje_ok, default=100)
    c.add_argument("--port", dest="puerto", metavar="PORT", type=int, default=8000)
    c.add_argument("--no-serve", dest="no_servir", action="store_true", help="only publish")
    c.set_defaults(f=enviar)

    c = s.add_parser("serve")
    c.add_argument("--port", dest="puerto", metavar="PORT", type=int, default=8000)
    c.add_argument("--lan", dest="red", action="store_true", help="visible to other devices on your network")
    c.set_defaults(f=servir)

    carpeta = "publicar" if Path("publicar/manifest.json").exists() and not Path("publish").exists() else "publish"  # la de la 0.1.0
    for nombre, c in s.choices.items():
        if nombre not in ("new", "create-key"):
            c.add_argument("--dir", dest="publicar", metavar="FOLDER", default=carpeta, help="folder you upload to the server")
    a = p.parse_args(en_ingles(sys.argv[1:]))
    a.f(a)


if __name__ == "__main__":
    main()
