#include "engine.h"

#include <ArduinoJson.h>

#include "util.h"

namespace sureota {

namespace {

const size_t MAX_KEYS = 4, MAX_SIGNATURES = 4;

// Letras, números y . _ - ; de 1 a `max` caracteres.
bool nameOk(const std::string& s, size_t max = 32) {
  if (s.empty() || s.size() > max) return false;
  for (char c : s)
    if (!isalnum((unsigned char)c) && c != '.' && c != '_' && c != '-') return false;
  return true;
}

bool hashOk(const std::string& hash) {
  return hash.size() == 64 && hash.find_first_not_of("0123456789abcdef") == std::string::npos;
}

bool versionOk(const std::string& v) {
  uint32_t n[3];
  return v.size() == strlen(v.c_str()) && parseVersion(v.c_str(), n);
}

std::string text(JsonVariantConst v) {
  JsonString s = v.as<JsonString>();
  return s.c_str() ? std::string(s.c_str(), s.size()) : std::string();
}

bool parsePayload(const std::string& raw, Package& p) {
  JsonDocument d;
  if (deserializeJson(d, raw.data(), raw.size()) || d["v"].as<int>() != 1) return false;
  p.product = text(d["product"]);
  p.hardware = text(d["hardware"]);
  p.channel = text(d["channel"]);
  p.version = text(d["version"]);
  p.sha256 = text(d["sha256"]);
  p.minFrom = text(d["min_from"]);
  p.notes = text(d["notes"]);
  std::string image = text(d["image"]);
  if (image == "firmware") p.image = Image::Firmware;
  else if (image == "filesystem") p.image = Image::Filesystem;
  else return false;
  if (!d["size"].is<uint32_t>()) return false;
  p.size = d["size"].as<uint32_t>();
  if (!nameOk(p.product) || !nameOk(p.hardware) || !nameOk(p.channel) || !versionOk(p.version) || !p.size) return false;
  if (!d["min_from"].isNull() && !versionOk(p.minFrom)) return false;
  if (!hashOk(p.sha256)) return false;
  return p.notes.size() <= 500;
}

}  // namespace

std::string encodeState(const State& s) {
  return s.hash + "|" + std::to_string(s.attempts) + "|" + (s.trial ? "1" : "0") + "|" + s.version + "|" + s.fsVersion;
}

bool decodeState(const std::string& v, State& s) {
  std::string part[5];
  size_t from = 0;
  for (int i = 0; i < 5; i++) {
    size_t bar = i < 4 ? v.find('|', from) : v.size();
    if (bar == std::string::npos) return false;
    part[i] = v.substr(from, bar - from);
    from = bar + 1;
  }
  // Validar todo antes de modificar el estado del llamador.
  if (part[1].empty() || part[1].size() > 3 || part[1].find_first_not_of("0123456789") != std::string::npos) return false;
  int attempts = atoi(part[1].c_str());
  if (attempts > 255 || (part[2] != "0" && part[2] != "1")) return false;
  if (!part[3].empty() && !versionOk(part[3])) return false;
  if (!part[4].empty() && !versionOk(part[4])) return false;
  if (attempts ? (!hashOk(part[0]) || part[3].empty()) : (!part[0].empty() || part[2] == "1")) return false;
  s.hash = part[0];
  s.attempts = (uint8_t)attempts;
  s.trial = part[2] == "1";
  s.version = part[3];
  s.fsVersion = part[4];
  return true;
}

uint8_t rolloutBucket(const std::string& deviceId, const std::string& sha256) {
  uint8_t h[32];
  Sha256 s;
  s.add(sha256.data(), sha256.size());
  s.add("|", 1);
  s.add(deviceId.data(), deviceId.size());
  s.finish(h);
  uint32_t n = ((uint32_t)h[0] << 24) | ((uint32_t)h[1] << 16) | ((uint32_t)h[2] << 8) | h[3];
  return (uint8_t)(n % 100);
}

Error Engine::begin(const Config& c) {
  if (writing_) return Error::Busy;
  if (rebootPending_) return Error::RebootPending;
  if (trial_) return Error::OnTrial;
  ready_ = selected_ = false;
  revertedNotice_ = confirmedNotice_ = false;
  done_ = total_ = hold_ = 0;
  status_ = 0;
  owed_ = false;
  job_ = JobState::Idle;
  jobError_ = Error::Ok;
  pkg_ = Package();
  cfg_ = c;
  // "SUREOTA1|producto|hardware|version|"
  std::string id = c.identity ? c.identity : "";
  std::string part[4];
  size_t from = 0;
  for (std::string& s : part) {
    size_t bar = id.find('|', from);
    if (bar == std::string::npos) return Error::BadConfig;
    s = id.substr(from, bar - from);
    from = bar + 1;
  }
  if (part[0] != "SUREOTA1" || from != id.size()) return Error::BadConfig;
  product_ = part[1];
  hardware_ = part[2];
  version_ = part[3];
  if (!nameOk(product_) || !nameOk(hardware_) || !versionOk(version_) || !nameOk(cfg_.channel)) return Error::BadConfig;
  // Sin firma solo si se pide y sin llaves: con las dos cosas parecería protegido sin estarlo.
  if (cfg_.allowUnsigned ? !cfg_.keys.empty()
                         : cfg_.keys.empty() || cfg_.keys.size() > MAX_KEYS || !cfg_.minSignatures || cfg_.minSignatures > cfg_.keys.size())
    return Error::BadConfig;
  for (size_t i = 0; i < cfg_.keys.size(); i++) {
    if (!publicKeyOk(cfg_.keys[i])) return Error::BadConfig;
    // La misma llave dos veces contaría como dos firmas.
    for (size_t j = 0; j < i; j++)
      if (!strcmp(cfg_.keys[i], cfg_.keys[j])) return Error::BadConfig;
  }
  if (!cfg_.manifestUrl.empty() && urlOrigin(cfg_.manifestUrl).empty()) return Error::BadConfig;
  if (!cfg_.maxAttempts || !cfg_.trialMs) return Error::BadConfig;
  if (p_.canRollback() && !c.manualConfirm && (c.healthy || !c.manifestUrl.empty()) && c.stableMs >= c.trialMs) return Error::BadConfig;
  deviceId_ = cfg_.deviceId.empty() ? p_.deviceId() : cfg_.deviceId;

  st_ = State();
  Error result = p_.load(st_) || !p_.canRollback() ? Error::Ok : Error::Storage;
  trial_ = p_.pendingVerify();
  trialStart_ = p_.millis();
  expired_ = proved_ = wasHealthy_ = false;
  if (st_.trial && !trial_) {
    // Se instaló una versión y esta no está a prueba: o ya se confirmó (y se fue la luz antes de anotarlo) o se regresó.
    bool confirmed = st_.version == version_;
    st_.trial = false;
    if (confirmed) {
      st_.hash.clear();
      st_.attempts = 0;
    }
    (confirmed ? confirmedNotice_ : revertedNotice_) = true;
    if (!p_.save(st_) && p_.canRollback()) result = Error::Storage;
  }
  ready_ = result == Error::Ok;
  schedule(cfg_.firstCheckMs);
  return result;
}

void Engine::schedule(uint32_t ms) {
  uint32_t spread = (uint32_t)((uint64_t)ms * cfg_.jitterPercent / 100);
  nextFrom_ = p_.millis();
  nextWait_ = ms + (spread ? p_.random() % spread : 0);
}

void Engine::wait(uint32_t ms) {
  uint32_t t = p_.millis();
  while (p_.millis() - t < ms) {
    feed();
    if (cfg_.cancelled && cfg_.cancelled()) return;
    p_.sleep(ms < 50 ? ms : 50);
  }
}

// ---- Elegir ----------------------------------------------------------------------------------------------------------

Error Engine::openWithRules(const std::string& url, uint32_t offset, Source::Opened& o) {
  o = Source::Opened();
  Error e = src_.open(url, offset, o);
  status_ = o.status;
  if (e != Error::Ok) src_.close();
  return e;
}

Error Engine::fetchManifest(std::string& out) {
  Source::Opened o;
  Error e = openWithRules(cfg_.manifestUrl, 0, o);
  if (e != Error::Ok) return e;
  if (o.total > cfg_.maxManifestBytes) e = Error::ManifestTooBig;
  std::unique_ptr<uint8_t[]> buf(new uint8_t[512]);
  uint32_t last = p_.millis();
  while (e == Error::Ok && (!o.total || out.size() < o.total)) {
    int n = src_.read(buf.get(), 512);
    if (n < 0) {
      if (o.total) e = Error::Connection;
      break;
    }
    if (n) {
      out.append((const char*)buf.get(), (size_t)n);
      last = p_.millis();
      feed();
      if (out.size() > cfg_.maxManifestBytes) e = Error::ManifestTooBig;
    } else {
      if (p_.millis() - last >= cfg_.stallTimeoutMs) e = Error::Timeout;
      p_.sleep(5);
    }
  }
  src_.close();
  return e;
}

Error Engine::check() {
  if (!ready_) return Error::NotReady;
  if (writing_) return Error::Busy;
  if (cfg_.manifestUrl.empty()) return Error::BadConfig;
  std::string manifest;
  selected_ = false;
  Error e = fetchManifest(manifest);
  return e == Error::Ok ? offer(manifest.data(), manifest.size(), cfg_.manifestUrl) : e;
}

Error Engine::offer(const char* manifest, size_t len, const std::string& baseUrl) {
  if (!ready_) return Error::NotReady;
  if (writing_) return Error::Busy;
  selected_ = false;
  if (len > cfg_.maxManifestBytes) return Error::ManifestTooBig;
  Error e = offerInner(manifest, len, baseUrl);
  if (rebootPending_) e = Error::RebootPending;
  // Otra instalación pisaría la copia a la que se regresaría si esta versión falla.
  else if (trial_ && e == Error::Ok) e = Error::OnTrial;
  selected_ = e == Error::Ok;
  return e;
}

bool Engine::blocked(const Package& pkg) const {
  return pkg.image == Image::Firmware && versionOk(pkg.version) && st_.attempts >= cfg_.maxAttempts && versionOk(st_.version) &&
         compareVersions(pkg.version.c_str(), st_.version.c_str()) <= 0;
}

Error Engine::offerInner(const char* manifest, size_t len, const std::string& baseUrl) {
  JsonDocument d;
  if (deserializeJson(d, manifest, len) || d["sureota"].as<int>() != 1 || !d["packages"].is<JsonArrayConst>()) return Error::BadManifest;

  // Si ninguno sirve se informa la razón más útil: la del paquete que estuvo más cerca de instalarse.
  static const Error order[] = {Error::NoMatch, Error::BadManifest, Error::BadSignature, Error::UpToDate, Error::NoSpace,
                                Error::NeedsNewer, Error::Blocked, Error::NotInRollout};
  int why = 0;
  auto reason = [&](Error e) {
    for (int i = 0; i < (int)(sizeof order / sizeof *order); i++)
      if (order[i] == e && i > why) why = i;
  };
  bool found[2] = {}, hasCurrent[2] = {};  // [0] firmware, [1] archivos
  Package best[2];

  for (JsonObjectConst item : d["packages"].as<JsonArrayConst>()) {
    feed();
    JsonString b64 = item["payload"].as<JsonString>();
    std::string raw;
    Package p;
    if (!b64.c_str() || !base64Decode(b64.c_str(), b64.size(), raw) || !parsePayload(raw, p)) {
      reason(Error::BadManifest);
      continue;
    }
    // Descartar lo ajeno antes de la firma solo ahorra tiempo: nada se acepta sin pasar por ella.
    if (p.product != product_ || p.hardware != hardware_ || p.channel != cfg_.channel) continue;

    size_t good = 0, seen = 0;
    bool used[MAX_KEYS] = {};
    for (JsonVariantConst s : item["signatures"].as<JsonArrayConst>()) {
      if (++seen > MAX_SIGNATURES) break;
      JsonString sb = s.as<JsonString>();
      std::string der;
      if (!sb.c_str() || !base64Decode(sb.c_str(), sb.size(), der)) continue;
      for (size_t k = 0; k < cfg_.keys.size(); k++) {
        if (used[k] || !signatureOk(cfg_.keys[k], raw, der)) continue;
        used[k] = true;
        good++;
        break;
      }
    }
    if (!cfg_.allowUnsigned && good < cfg_.minSignatures) {
      reason(Error::BadSignature);
      continue;
    }
    proved_ = true;

    bool fs = p.image == Image::Filesystem;
    if (fs && !cfg_.allowFilesystem) continue;
    std::string current = fs ? (versionOk(st_.fsVersion) ? st_.fsVersion : "0.0.0") : version_;
    int cmp = compareVersions(p.version.c_str(), current.c_str());
    if (cmp == 0) hasCurrent[fs] = true;
    if (cmp == 0 || (cmp < 0 && !cfg_.allowDowngrade)) {
      reason(Error::UpToDate);
      continue;
    }
    if (p.size > flash_.capacity(p.image)) {
      reason(Error::NoSpace);
      continue;
    }
    if (!p.minFrom.empty() && compareVersions(version_.c_str(), p.minFrom.c_str()) < 0) {
      reason(Error::NeedsNewer);
      continue;
    }
    // Bloquea también las anteriores: si no, con dos versiones malas publicadas iría y vendría entre ellas sin fin.
    if (blocked(p)) {
      reason(Error::Blocked);
      continue;
    }
    int rollout = 100;
    if (!item["rollout"].isNull()) rollout = item["rollout"].is<int>() ? item["rollout"].as<int>() : 0;
    p.rollout = (uint8_t)(rollout < 0 ? 0 : rollout > 100 ? 100 : rollout);
    if (rolloutBucket(deviceId_, p.sha256) >= p.rollout) {
      reason(Error::NotInRollout);
      continue;
    }
    p.url = resolveUrl(baseUrl, text(item["url"]));
    if (!found[fs] || compareVersions(p.version.c_str(), best[fs].version.c_str()) > 0) best[fs] = p;
    found[fs] = true;
  }
  // Con allowDowngrade: si la versión instalada sigue publicada no se baja a otra, o iría y vendría entre las dos.
  for (int i = 0; i < 2; i++) {
    std::string current = i ? st_.fsVersion : version_;
    if (found[i] && hasCurrent[i] && compareVersions(best[i].version.c_str(), current.c_str()) < 0) {
      found[i] = false;
      reason(Error::UpToDate);
    }
  }
  if (!found[0] && !found[1]) return order[why];
  pkg_ = best[found[0] ? 0 : 1];  // el firmware va antes que los archivos
  return Error::Ok;
}

// ---- Instalar --------------------------------------------------------------------------------------------------------

Error Engine::available() {
  if (writing_) return Error::Busy;
  if (trial_) return Error::OnTrial;
  if (rebootPending_) return Error::RebootPending;
  return canInstall() ? Error::Ok : Error::Busy;
}

Error Engine::looseAllowed(Image image) const {
  if (!ready_) return Error::NotReady;
  if (!cfg_.allowUnsigned || (image == Image::Filesystem && !cfg_.allowFilesystem)) return Error::BadConfig;
  return Error::Ok;
}

void Engine::drop() {
  if (writing_) flash_.abort();
  writing_ = false;
}

// Se llama con el estado ya al día: quien escucha puede volver a llamar al motor.
Error Engine::report(Error e) {
  if (!owed_) return e;
  owed_ = false;
  results_++;
  if (job_ == JobState::Installing) {
    jobError_ = e;
    job_ = e == Error::Ok ? JobState::Done : JobState::Failed;
  }
  emit(e == Error::Ok ? Event::Installed : Event::Failed, e);
  return e;
}

Error Engine::beginWrite() {
  if (!ready_ || !selected_) return Error::NotReady;
  Error e = available();
  if (e != Error::Ok) return e;
  if (blocked(pkg_)) return Error::Blocked;
  upload_ = pkg_.sha256.empty();  // sin manifiesto no hay huella que comparar
  if (upload_) {
    selected_ = false;  // no se puede repetir sin volver a subir
    foreign_ = false;
    tail_.clear();
    found_.clear();
  }
  // Si no se puede anotar qué versión de archivos quedó, se volvería a instalar en cada revisión.
  if (pkg_.image == Image::Filesystem) {
    State next = st_;
    // Se va a borrar: si la subida se corta, la versión anotada ya no sería cierta.
    if (upload_) next.fsVersion.clear();
    if (!p_.save(next)) return Error::Storage;
    st_ = next;
  }
  done_ = 0;
  total_ = pkg_.size;
  owed_ = true;
  emit(Event::Installing);
  if (!flash_.begin(pkg_.image, pkg_.size)) {
    flash_.abort();
    return report(Error::Flash);
  }
  sha_.reset();
  writing_ = true;
  return Error::Ok;
}

Error Engine::beginUpload(uint32_t size, Image image) {
  Error e = looseAllowed(image);
  if (e != Error::Ok) return e;
  if (job_ == JobState::Queued || job_ == JobState::Installing) return Error::Busy;
  if ((e = available()) != Error::Ok) return e;
  if (!size) return Error::SizeMismatch;
  if (size > capacity(image)) return Error::NoSpace;
  pkg_ = Package();
  pkg_.product = product_;
  pkg_.hardware = hardware_;
  pkg_.image = image;
  pkg_.size = size;
  selected_ = true;
  e = beginWrite();
  selected_ = false;
  return e;
}

Error Engine::installFrom(const std::string& url, Image image) {
  Error e = looseAllowed(image);
  if (e != Error::Ok) return e;
  if (resolveUrl("", url).empty()) return Error::BadConfig;  // tiene que ser una dirección http(s) completa
  if ((e = available()) != Error::Ok) return e;
  pkg_ = Package();
  pkg_.product = product_;
  pkg_.hardware = hardware_;
  pkg_.image = image;
  pkg_.url = url;
  selected_ = true;
  e = installInner();
  selected_ = false;
  return e;
}

Error Engine::queueInstall(const std::string& url, Image image) {
  Error e = looseAllowed(image);
  if (e != Error::Ok) return e;
  if (resolveUrl("", url).empty()) return Error::BadConfig;
  if (writing_ || job_ == JobState::Queued || job_ == JobState::Installing) return Error::Busy;
  if (trial_) return Error::OnTrial;
  if (rebootPending_) return Error::RebootPending;
  jobUrl_ = url;
  jobImage_ = image;
  jobError_ = Error::Ok;
  job_ = JobState::Queued;
  return Error::Ok;
}

void Engine::runJob() {
  done_ = total_ = 0;  // aquí y no en queueInstall(): puede llegar de otra tarea mientras se escribe
  job_ = JobState::Installing;
  uint32_t before = results_;
  Error e = installFrom(jobUrl_, jobImage_);
  if (results_ == before) {  // falló antes de Installing: el aviso se da aquí
    jobError_ = e;
    job_ = JobState::Failed;
    emit(Event::Failed, e);
  } else if (e == Error::Ok) {
    // Un momento antes de reiniciar, para que quien lo pidió alcance a preguntar cómo quedó.
    holdFrom_ = p_.millis();
    hold_ = 5000;
  }
}

// Busca "SUREOTA1|producto|hardware|version|" aunque llegue partido entre dos bloques.
void Engine::findIdentity(const uint8_t* data, size_t len) {
  const size_t LONGEST = 100;
  tail_.append((const char*)data, len);
  size_t at = 0;
  while ((at = tail_.find("SUREOTA1|", at)) != std::string::npos) {
    if (tail_.size() - at < LONGEST && done_ < pkg_.size) break;  // puede faltar el resto
    size_t from = at + 9;
    std::string part[3];
    bool whole = true;
    for (std::string& s : part) {
      size_t bar = tail_.find('|', from);
      if (bar == std::string::npos || bar - from > 32) {
        whole = false;
        break;
      }
      s = tail_.substr(from, bar - from);
      from = bar + 1;
    }
    if (whole && nameOk(part[0]) && nameOk(part[1]) && versionOk(part[2])) {
      if (part[0] != product_ || part[1] != hardware_ || (!found_.empty() && found_ != part[2])) foreign_ = true;
      else found_ = part[2];
    }
    at += 9;
  }
  // Se conserva lo que aún no se ha podido revisar.
  size_t keep = at != std::string::npos ? tail_.size() - at : tail_.size() < 8 ? tail_.size() : 8;
  tail_.erase(0, tail_.size() - keep);
}

void Engine::abortWrite() {
  if (!writing_) return;
  drop();
  report(Error::Cancelled);
}

Error Engine::writeInner(const uint8_t* data, size_t len) {
  if (!writing_) return Error::NotReady;
  if (len > pkg_.size - done_) return Error::SizeMismatch;
  if (!len) return Error::Ok;
  if (!flash_.write(data, len)) return Error::Flash;
  sha_.add(data, len);
  done_ += (uint32_t)len;
  if (upload_ && pkg_.image == Image::Firmware) findIdentity(data, len);
  feed();
  if (cfg_.onProgress) cfg_.onProgress(done_, pkg_.size);
  return Error::Ok;
}

Error Engine::write(const uint8_t* data, size_t len) {
  Error e = writeInner(data, len);
  if (e != Error::Ok && writing_) {
    drop();
    report(e);
  }
  return e;
}

Error Engine::endWrite() {
  if (!writing_) return Error::NotReady;
  return report(endInner());
}

Error Engine::endInner() {
  bool fs = pkg_.image == Image::Filesystem;
  Error e = Error::Ok;
  if (done_ != pkg_.size) e = Error::SizeMismatch;
  else if (upload_) {
    pkg_.sha256 = sha_.hex();
    pkg_.version = found_;  // los archivos no llevan identidad: versión vacía, no se sabe cuál es
    if (!fs && (foreign_ || found_.empty())) e = Error::NoMatch;
    else if (blocked(pkg_)) e = Error::Blocked;
  } else if (sha_.hex() != pkg_.sha256) e = Error::HashMismatch;
  if (e != Error::Ok) {
    drop();
    return e;
  }
  State before = st_;
  if (!fs) {
    // Se anota ANTES de activarla: si se anotara después y se fuera la luz, una versión mala se reinstalaría sin fin.
    st_.attempts = st_.hash == pkg_.sha256 ? (uint8_t)(st_.attempts + 1) : 1;
    st_.hash = pkg_.sha256;
    st_.version = pkg_.version;
    st_.trial = true;
    // Sin regreso automático no hay reinstalación sin fin que evitar: ahí guardar es opcional.
    if (!p_.save(st_) && p_.canRollback()) {
      st_ = before;
      drop();
      return Error::Storage;
    }
  }
  writing_ = false;
  if (!flash_.finish()) {
    flash_.abort();
    // Sigue contando como intento: una imagen que el arranque rechaza no se debe bajar para siempre.
    st_.trial = false;
    p_.save(st_);
    if (blocked(pkg_)) selected_ = false;
    return Error::Activate;
  }
  selected_ = false;
  if (fs) {
    // Los archivos quedan en uso sin reiniciar. Los anteriores ya no existen: no hay copia de respaldo.
    st_.fsVersion = pkg_.version;
    return p_.save(st_) ? Error::Ok : Error::Storage;
  }
  rebootPending_ = true;
  return Error::Ok;
}

Error Engine::installInner() {
  if (!ready_ || !selected_) return Error::NotReady;
  if (pkg_.url.empty()) return Error::BadManifest;
  Source::Opened o;
  const uint32_t CHUNK = 1024;
  std::unique_ptr<uint8_t[]> buf(new uint8_t[CHUNK]);  // la pila del ESP8266 es muy chica
  uint8_t failures = 0;
  uint32_t delay = cfg_.retryDelayMs;
  Error e = Error::Ok;
  bool loose = pkg_.sha256.empty();  // sin manifiesto: el tamaño lo dice el servidor
  bool begun = false;

  for (;;) {
    // Si alguien llamó a abortWrite() no se vuelve a empezar.
    if (begun && !writing_) {
      e = Error::Cancelled;
      break;
    }
    e = openWithRules(pkg_.url, writing_ ? done_ : 0, o);
    if (e == Error::Ok) {
      uint32_t want = writing_ ? done_ : 0;
      if (loose && !begun) {
        if (!o.total) e = Error::SizeMismatch;
        else if (o.total > capacity(pkg_.image)) e = Error::NoSpace;
        else pkg_.size = o.total;
      } else if ((loose || o.total) && o.total != pkg_.size) {
        // Sin huella, al reanudar solo el tamaño dice que sigue siendo el mismo archivo: tiene que repetirlo.
        e = Error::SizeMismatch;
      }
      if (e == Error::Ok && o.offset != 0 && o.offset != want) e = Error::Http;
      // La flash se empieza a borrar hasta que el servidor ya respondió bien.
      if (e == Error::Ok && !writing_) {
        e = beginWrite();
        begun = e == Error::Ok;
      }
      // Si el servidor ignoró el rango, lo que ya se tiene se lee y se descarta.
      uint32_t skip = want - o.offset;
      uint32_t last = p_.millis();
      while (e == Error::Ok && done_ < pkg_.size) {
        if (cfg_.cancelled && cfg_.cancelled()) {
          e = Error::Cancelled;
          break;
        }
        uint32_t left = skip ? skip : pkg_.size - done_;
        int n = src_.read(buf.get(), left < CHUNK ? left : CHUNK);
        if (n < 0) {
          e = Error::Connection;
        } else if (n == 0) {
          if (p_.millis() - last >= cfg_.stallTimeoutMs) e = Error::Timeout;
          p_.sleep(5);
        } else {
          last = p_.millis();
          if (skip) {
            skip -= (uint32_t)n;
            feed();
          } else {
            e = writeInner(buf.get(), (size_t)n);
            failures = 0;
            delay = cfg_.retryDelayMs;
          }
        }
      }
      src_.close();
      if (begun && !writing_) {
        e = Error::Cancelled;
        break;
      }
      if (e == Error::Ok) return endWrite();
    }
    // Solo se reintenta lo que puede arreglarse solo.
    bool retry = e == Error::Connection || e == Error::Timeout || (e == Error::Http && (o.status >= 500 || o.status == 429));
    if (!retry || failures >= cfg_.downloadRetries) break;
    failures++;
    wait(delay);
    if (cfg_.cancelled && cfg_.cancelled()) {
      e = Error::Cancelled;
      break;
    }
    delay = delay >= 15000 ? 30000 : delay * 2;
  }
  drop();
  return report(e);
}

Error Engine::install() {
  Error e = available();
  return e == Error::Ok ? installInner() : e;
}

// ---- Prueba de la versión nueva --------------------------------------------------------------------------------------

bool Engine::trialExpired() {
  if (p_.millis() - trialStart_ >= cfg_.trialMs) expired_ = true;
  return expired_;
}

Error Engine::confirm() {
  if (!trial_) return Error::Ok;
  if (trialExpired()) return Error::Timeout;
  if (!ready_) return Error::Storage;
  if (!p_.markValid()) return Error::Flash;
  trial_ = false;
  st_.trial = false;
  st_.hash.clear();
  st_.attempts = 0;
  Error e = p_.save(st_) ? Error::Ok : Error::Storage;
  emit(Event::Confirmed, e);
  return e;
}

void Engine::revert() {
  if (trial_) p_.markInvalidAndRestart();
}

Error Engine::forgetFailures() {
  if (!ready_) return Error::NotReady;
  if (trial_ || st_.trial) return Error::OnTrial;
  State cleared = st_;
  cleared.hash.clear();
  cleared.attempts = 0;
  if (!p_.save(cleared)) return Error::Storage;
  st_ = cleared;
  return Error::Ok;
}

void Engine::trialStep() {
  if (trialExpired()) {
    if (canInstall()) revert();
    return;
  }
  if (!ready_) return;
  uint32_t now = p_.millis();
  // Sin ninguna señal de salud configurada no se confirma sola: hay que llamar a confirm().
  bool automatic = !cfg_.manualConfirm && (cfg_.healthy || !cfg_.manifestUrl.empty());
  bool ok = automatic && (cfg_.manifestUrl.empty() || proved_) && (!cfg_.healthy || cfg_.healthy());
  if (ok && !wasHealthy_) healthySince_ = now;
  wasHealthy_ = ok;
  if (ok && now - healthySince_ >= cfg_.stableMs) confirm();
}

void Engine::handle() {
  // Con estado ilegible se mantiene la vigilancia del arranque, sin instalar ni confirmar.
  if (!ready_) {
    if (trial_) trialStep();
    return;
  }
  if (revertedNotice_) {
    revertedNotice_ = false;
    emit(Event::Reverted);
  }
  if (confirmedNotice_) {
    confirmedNotice_ = false;
    emit(Event::Confirmed);
  }
  if (trial_) trialStep();
  // Si canInstall dice que no, lo pedido espera. A prueba o con reinicio pendiente se intenta para avisar que no se puede.
  if (job_ == JobState::Queued && !writing_ && (trial_ || rebootPending_ || canInstall())) {
    runJob();
    return;
  }
  if (expired_ || writing_) return;
  if (rebootPending_) {
    if (cfg_.autoReboot && p_.millis() - holdFrom_ >= hold_ && canInstall()) p_.restart();
    return;
  }
  if (cfg_.manifestUrl.empty()) return;
  bool proving = trial_ && !proved_ && !cfg_.manualConfirm;  // a prueba revisa aunque checkEveryMs sea 0
  if ((!cfg_.checkEveryMs && !proving) || p_.millis() - nextFrom_ < nextWait_) return;

  Error e = check();
  if (e == Error::Ok) {
    emit(Event::Available);
    if (cfg_.autoInstall) {
      uint32_t before = results_;
      e = install();
      // Si llegó a Installing, el resultado ya se avisó.
      if (e != Error::Ok && e != Error::Busy && results_ == before) emit(Event::Failed, e);
    }
  } else if (e <= Error::RebootPending) {
    emit(Event::NoUpdate, e);
  } else {
    emit(Event::Failed, e);
  }
  // Mientras falta probar la conexión, o el equipo estaba ocupado, se vuelve a intentar pronto.
  bool soon = (trial_ && !proved_) || e == Error::Busy || e == Error::ClockNotSet;
  schedule(soon || !cfg_.checkEveryMs ? 30000 : cfg_.checkEveryMs);
}

}  // namespace sureota
