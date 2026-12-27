// Lo del portal que no depende del servidor web: la página y los JSON que pide. Sirve igual con uno asíncrono, que debe
// ofrecer bajo una misma ruta: GET "" (la página), GET /info y /status; POST /manifest, /upload?size=&target= y /url (url, target).
#pragma once
#include <ArduinoJson.h>

#include <string>

#include "engine.h"

#if defined(ARDUINO)
#include <Arduino.h>
#elif !defined(PROGMEM)
#define PROGMEM
#endif

namespace sureota {

struct PortalOptions {
  std::string title, accent;  // accent: "#rrggbb"; la página ignora cualquier otra cosa
  bool urlMode = false;       // instalar desde una dirección (solo sin firma)
  bool filesystem = false;    // escribir la partición de archivos
  bool open = false;          // sin contraseña
};

// "" o "firmware", o "filesystem". Otra cosa no vale: no se adivina qué borrar.
inline bool portalTarget(const std::string& s, Image& image) {
  image = s == "filesystem" ? Image::Filesystem : Image::Firmware;
  return s.empty() || s == "firmware" || s == "filesystem";
}

inline std::string portalInfo(Engine& e, const PortalOptions& o) {
  JsonDocument d;
  d["product"] = e.product();
  d["hardware"] = e.hardware();
  d["version"] = e.version();
  d["signed"] = !e.allowsUnsigned();
  d["password"] = !o.open;
  d["capacity"] = e.capacity(Image::Firmware);
  d["fsCapacity"] = e.capacity(Image::Filesystem);
  d["url"] = o.urlMode && e.allowsUnsigned();
  d["filesystem"] = o.filesystem && e.allowsFilesystem();
  d["title"] = o.title;
  d["accent"] = o.accent;
  std::string out;
  serializeJson(d, out);
  return out;
}

inline std::string portalStatus(const Engine& e) {
  static const char* const names[] = {"idle", "queued", "installing", "done", "failed"};
  JsonDocument d;
  d["state"] = names[(int)e.jobState()];
  d["error"] = errorText(e.jobError());
  // En espera, los contadores todavía son los de la instalación anterior.
  bool queued = e.jobState() == JobState::Queued;
  d["written"] = queued ? 0 : e.written();
  d["total"] = queued ? 0 : e.total();
  std::string out;
  serializeJson(d, out);
  return out;
}

static const char PORTAL_PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><meta name="color-scheme" content="light dark">
<title>Firmware update</title>
<style>
:root{--bg:#eef2f6;--card:#fff;--text:#0f1e2b;--mute:#5a6b7a;--line:#dbe3ea;--soft:#f5f8fa;--accent:#0b6bcb;--on:#fff;--good:#137a41;--bad:#b3261e;--warn:#8a5200}
@media(prefers-color-scheme:dark){:root{--bg:#0c131a;--card:#141e27;--text:#e8eef3;--mute:#9aabba;--line:#27343f;--soft:#19252f;--accent:#4aa3f0;--on:#06121d;--good:#5fd08f;--bad:#ff8f87;--warn:#f0b354}}
*{box-sizing:border-box;margin:0}
[hidden]{display:none!important}
body{font:15px/1.5 system-ui,-apple-system,"Segoe UI",sans-serif;background:var(--bg);color:var(--text);min-height:100vh;display:grid;place-items:center;padding:1rem}
main{width:100%;max-width:27rem;background:var(--card);border:1px solid var(--line);border-radius:16px;padding:1.5rem;box-shadow:0 12px 32px #0b1e2e14}
header{display:flex;align-items:center;gap:.75rem;margin-bottom:1.25rem}
header svg{width:36px;height:36px;flex:none;fill:var(--accent)}
header path+path{fill:none;stroke:var(--on);stroke-width:2.2;stroke-linecap:round;stroke-linejoin:round}
h1{font-size:1.15rem;line-height:1.25}
header p{font-size:.85rem;color:var(--mute);overflow-wrap:anywhere}
dl{display:grid;grid-template-columns:1fr 1fr;gap:1px;background:var(--line);border:1px solid var(--line);border-radius:10px;overflow:hidden}
dl div{background:var(--soft);padding:.6rem .75rem;min-width:0}
dt{font-size:.72rem;color:var(--mute)}
dd{font-weight:600;font-variant-numeric:tabular-nums;overflow-wrap:anywhere}
#s{font-size:.8rem;margin:.6rem 0 1.1rem;color:var(--mute)}
#s.open{color:var(--warn)}
.file{position:relative;display:block;border:1.5px dashed var(--line);border-radius:10px;padding:.9rem 1rem;margin-bottom:.75rem;text-align:center;cursor:pointer}
.file:hover,.file.over,.file:focus-within{border-color:var(--accent);background:var(--soft)}
.file:focus-within{outline:2px solid var(--accent);outline-offset:2px}
.file.full{border-style:solid}
.file b{display:block;overflow-wrap:anywhere}
.file span{font-size:.8rem;color:var(--mute)}
.file input{position:absolute;inset:0;width:100%;opacity:0;cursor:pointer}
button{width:100%;font:inherit;font-weight:600;padding:.8rem;border:0;border-radius:10px;background:var(--accent);color:var(--on);cursor:pointer}
button:disabled{opacity:.45;cursor:default}
button:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
progress{display:block;width:100%;height:8px;margin-top:1rem;border:0;border-radius:99px;overflow:hidden;background:var(--line);appearance:none}
progress::-webkit-progress-bar{background:var(--line)}
progress::-webkit-progress-value{background:var(--accent)}
progress::-moz-progress-bar{background:var(--accent)}
#r{margin-top:.75rem;text-align:center;font-size:.9rem;font-variant-numeric:tabular-nums}
#r:empty{display:none}
#r.good{color:var(--good);font-weight:600}
#r.bad{color:var(--bad);font-weight:600}
fieldset{border:0;padding:0;margin:0 0 .75rem}
legend,.url{font-size:.8rem;color:var(--mute)}
fieldset label{display:inline-flex;align-items:center;gap:.4rem;margin-right:1rem;cursor:pointer}
input{accent-color:var(--accent)}
.url{display:block;margin-bottom:.75rem}
.url input{display:block;width:100%;margin-top:.25rem;font:inherit;font-size:.95rem;padding:.7rem .75rem;color:var(--text);background:var(--soft);border:1px solid var(--line);border-radius:10px}
.url input:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
.warn{color:var(--bad);font-size:.85rem;font-weight:600;margin-bottom:.75rem}
</style>
<main>
<header>
<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 2 4 5v6c0 5 3.400 9 8 11 4.600-2 8-6 8-11V5z"/><path d="m8.500 12 2.500 2.500 4.500-5"/></svg>
<div><h1 id="h">Firmware update</h1><p id="d">Reading the device...</p></div>
</header>
<dl>
<div><dt>Installed version</dt><dd id="v">-</dd></div>
<div><dt id="cl">Room for firmware</dt><dd id="c">-</dd></div>
</dl>
<p id="s">&nbsp;</p>
<fieldset id="mode" hidden><legend>Source</legend>
<label><input type="radio" name="mode" value="file" checked>Upload a file</label>
<label><input type="radio" name="mode" value="url">From a URL</label></fieldset>
<fieldset id="target" hidden><legend>What to install</legend>
<label><input type="radio" name="target" value="firmware" checked>Firmware</label>
<label><input type="radio" name="target" value="filesystem">Filesystem</label></fieldset>
<p class="warn" id="w" role="alert" hidden>A filesystem image erases all files stored on the device. There is no backup.</p>
<label class="file" id="ml" hidden><b>Choose manifest.json</b><span>Signature of the new version</span><input id="m" type="file" accept=".json"></label>
<label class="file" id="bl"><b>Choose firmware (.bin)</b><span>or drop it here</span><input id="b" type="file" accept=".bin"></label>
<label class="url" id="ul" hidden>Address of the .bin file<input id="u" type="url" placeholder="https://example.com/firmware.bin"></label>
<button id="i" disabled>Install update</button>
<progress id="p" max="100" value="0" aria-label="Progress" hidden></progress>
<p id="r" role="status"></p>
</main>
<script>
const $ = id => document.getElementById(id);
const base = location.pathname.replace(/\/+$/, "");
const say = (text, kind = "") => { $("r").textContent = text; $("r").className = kind; };
const size = n => n < 1048576 ? Math.ceil(n / 1024) + " KB" : (n / 1048576).toFixed(2) + " MB";
const picked = name => document.querySelector(`input[name=${name}]:checked`).value;
const ERASE = "This erases all files stored on the device. Continue?";
let info, busy = false;

async function get(path, ms) {
  const c = new AbortController(), t = setTimeout(() => c.abort(), ms);
  try {
    const r = await fetch(base + path, {signal: c.signal, cache: "no-store"});
    if (!r.ok) throw r.status;
    return await r.json();
  } finally {
    clearTimeout(t);
  }
}

function box(id, title, hint) {
  const input = $(id), f = input.files[0], label = input.parentNode;
  label.children[0].textContent = f ? f.name : title;
  label.children[1].textContent = f ? size(f.size) : hint;
  label.classList.toggle("full", !!f);
}

function sync() {
  const fs = picked("target") === "filesystem", byUrl = picked("mode") === "url", f = $("b").files[0];
  box("m", "Choose manifest.json", "Signature of the new version");
  box("b", fs ? "Choose filesystem image (.bin)" : "Choose firmware (.bin)", "or drop it here");
  $("bl").hidden = byUrl;
  $("ul").hidden = !byUrl;
  $("w").hidden = !fs;
  if (!info) return;
  const room = fs ? info.fsCapacity : info.capacity;
  $("cl").textContent = fs ? "Room for files" : "Room for firmware";
  $("c").textContent = size(room);
  // With signed updates the manifest says what the file is, so the device checks the size.
  const big = !info.signed && !byUrl && f && f.size > room;
  if (big) say("That file does not fit in this device.", "bad");
  $("i").disabled = busy || big || !(byUrl ? $("u").value.trim() : f && (!info.signed || $("m").files[0]));
}

function lock(on) {
  busy = on;
  for (const input of document.querySelectorAll("input")) input.disabled = on;
  sync();
}

function fail(why) {
  say("Not installed: " + why, "bad");
  $("p").hidden = true;
  lock(false);
}

function unknown() {
  $("p").hidden = true;
  lock(false);
  say("No answer from the device. It may still be installing: reload the page to check the version.", "bad");
}

function done(fs) {
  $("p").hidden = true;
  if (!fs) return say("Installed. The device is restarting.", "good");
  lock(false);
  say("Files installed. Restart the device if the app does not reload them.", "good");
}

async function load() {
  const j = info = await get("/info", 10000);
  $("d").textContent = `${j.product} on ${j.hardware}`;
  $("v").textContent = j.version;
  if (j.title) $("h").textContent = document.title = j.title;
  if (/^#[0-9a-f]{6}$/i.test(j.accent)) {
    const n = parseInt(j.accent.slice(1), 16);
    const light = 0.299 * (n >> 16) + 0.587 * (n >> 8 & 255) + 0.114 * (n & 255) > 150;
    document.documentElement.style.setProperty("--accent", j.accent);
    document.documentElement.style.setProperty("--on", light ? "#06121d" : "#fff");
  }
  $("s").textContent = j.signed ? "Signed updates only."
    : j.password ? "Unsigned updates: anyone with the password can install firmware."
    : "No password: anyone on this network can install firmware.";
  $("s").className = j.signed ? "" : "open";
  $("ml").hidden = !j.signed;
  $("mode").hidden = !j.url;
  $("target").hidden = j.signed || !j.filesystem;
  sync();
}

// The device does not answer while it downloads, so failed or slow polls are expected.
async function follow(fs) {
  let heard = Date.now();
  say("Downloading. The device may not answer until it finishes.");
  $("p").removeAttribute("value");
  $("p").hidden = false;
  for (;;) {
    await new Promise(r => setTimeout(r, 1000));
    let s;
    try {
      s = await get("/status", 20000);
      heard = Date.now();
    } catch (e) {
      // An HTTP error or a long silence does not tell how the install went.
      if (typeof e !== "number" && Date.now() - heard < 180000) continue;
      return unknown();
    }
    if (s.state === "done") return done(fs);
    if (s.state === "failed") return fail(s.error);
    if (s.state === "idle") break;  // it restarted before we could ask how it went
    if (s.total) {
      $("p").value = 100 * s.written / s.total;
      say(`Downloading ${Math.round(100 * s.written / s.total)}%`);
    }
  }
  $("p").hidden = true;
  await load().catch(() => {});
  lock(false);
  say(`The device restarted. It is running version ${info.version}.`);
}

function upload(b, fs) {
  const f = new FormData();
  f.append("bin", b);
  const x = new XMLHttpRequest(), start = Date.now();
  x.open("POST", `${base}/upload?size=${b.size}&target=${fs ? "filesystem" : "firmware"}`);
  x.setRequestHeader("X-SureOTA", "1");
  $("p").value = 0;
  $("p").hidden = false;
  x.upload.onprogress = e => {
    const sent = Math.round(100 * e.loaded / e.total);
    $("p").value = sent;
    say(sent < 100 ? `Uploading ${sent}% · ${Math.round(e.loaded / 1.024 / Math.max(1, Date.now() - start))} KB/s` : "Checking...");
  };
  x.onload = () => x.status === 200 ? done(fs) : fail(x.responseText);
  x.onerror = () => fail("lost the connection to the device");
  x.send(f);
}

for (const input of document.querySelectorAll("input")) {
  input.oninput = input.onchange = () => { say(""); sync(); };
  if (input.type !== "file") continue;
  const label = input.parentNode;
  input.ondragenter = () => label.classList.add("over");
  input.ondragleave = input.ondrop = () => label.classList.remove("over");
}

$("i").onclick = async () => {
  let fs = picked("target") === "filesystem";
  const byUrl = picked("mode") === "url", m = $("m").files[0], b = $("b").files[0], url = $("u").value.trim();
  if (fs && !info.signed && !confirm(ERASE)) return;
  lock(true);
  say("Starting...");
  try {
    if (info.signed && !byUrl) {
      const r = await fetch(base + "/manifest", {method: "POST", headers: {"X-SureOTA": "1", "Content-Type": "application/json"}, body: await m.text()});
      const answer = await r.text();
      if (!r.ok) throw answer;
      fs = answer === "filesystem";
      if (fs && !confirm(ERASE)) return fail("cancelled");
    }
    if (!byUrl) return upload(b, fs);
    const r = await fetch(base + "/url", {method: "POST", headers: {"X-SureOTA": "1"}, body: new URLSearchParams({url, target: picked("target")})});
    if (!r.ok) throw await r.text();
    await follow(fs);
  } catch (e) {
    fail(e);
  }
};

load().catch(() => { $("d").textContent = "Not connected"; say("Could not read the device. Reload the page.", "bad"); });
</script></html>)HTML";

}  // namespace sureota
