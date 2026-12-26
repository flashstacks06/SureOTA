#include "reporter.h"

#include <ArduinoJson.h>

#include "util.h"

namespace sureota {

static const size_t MAX_QUEUE = 8;

static const char* eventText(Event e) {
  switch (e) {
    case Event::Available: return "disponible";
    case Event::NoUpdate: return "sin_cambios";
    case Event::Installing: return "instalando";
    case Event::Installed: return "instalada";
    case Event::Failed: return "fallo";
    case Event::Confirmed: return "confirmada";
    case Event::Reverted: return "regreso";
  }
  return "?";
}

Error Reporter::begin(const ReportConfig& c) {
  ready_ = false;
  cfg_ = c;
  std::string origin = urlOrigin(c.url);
  if (origin.empty() || c.code.empty() || engine_.product().empty()) return Error::BadConfig;
  if (cfg_.everyMs < 30000) cfg_.everyMs = 30000;
  target_ = resolveUrl(c.url, "/api/avisos");
  if (!link_.loadSecret(secret_)) return Error::Storage;
  if (secret_.size() != 64) {
    // Cada equipo inventa su propio secreto y el panel lo liga a él la primera vez que lo ve.
    secret_.clear();
    for (int i = 0; i < 8; i++) {
      uint32_t r = link_.random();
      for (int k = 0; k < 8; k++, r >>= 4) secret_ += "0123456789abcdef"[r & 15];
    }
    if (!link_.saveSecret(secret_)) return Error::Storage;
  }
  engine_.observe([this](Event e, Error err) {
    // Lo que pasa en cada revisión sin novedad no se manda.
    if (e == Event::NoUpdate && err != Error::Blocked) return;
    if (e == Event::Available || e == Event::Installing) return;
    std::string v = e == Event::Confirmed ? engine_.version() : engine_.failedVersion();
    if (v.empty() && !engine_.package().version.empty()) v = engine_.package().version;
    if (!queue_.empty() && queue_.back().event == e && queue_.back().error == err && queue_.back().version == v) return;
    if (queue_.size() >= MAX_QUEUE) queue_.erase(queue_.begin());
    queue_.push_back({e, err, v});
    soon_ = true;
  });
  from_ = link_.millis();
  wait_ = 5000 + link_.random() % 5000;
  failures_ = 0;
  ready_ = true;
  return Error::Ok;
}

std::string Reporter::body() const {
  JsonDocument d;
  d["v"] = 1;
  d["device"] = engine_.deviceId();
  d["product"] = engine_.product();
  d["hardware"] = engine_.hardware();
  d["channel"] = engine_.channel();
  d["version"] = engine_.version();
  d["trial"] = engine_.onTrial();
  d["rollback"] = engine_.canRollback();
  d["interval"] = cfg_.everyMs / 1000;
  d["uptime"] = link_.millis() / 1000;
  if (link_.rssi()) d["rssi"] = link_.rssi();
  if (link_.freeHeap()) d["heap"] = link_.freeHeap();
  JsonArray events = d["events"].to<JsonArray>();
  for (const Item& i : queue_) {
    JsonObject o = events.add<JsonObject>();
    o["event"] = eventText(i.event);
    o["error"] = errorText(i.error);
    if (!i.version.empty()) o["version"] = i.version;
  }
  std::string out;
  serializeJson(d, out);
  return out;
}

void Reporter::send() {
  size_t sent = queue_.size();
  status_ = link_.post(target_, body(), secret_, cfg_.code);
  from_ = link_.millis();
  if (status_ >= 200 && status_ < 300) {
    queue_.erase(queue_.begin(), queue_.begin() + (long)sent);
    failures_ = 0;
    wait_ = cfg_.everyMs + link_.random() % (cfg_.everyMs / 10);
    return;
  }
  // Lo pendiente se queda en la cola. Se espera cada vez más, hasta el intervalo normal.
  if (failures_ < 10) failures_++;
  uint32_t w = 15000u << (failures_ < 6 ? failures_ : 6);
  wait_ = (w < cfg_.everyMs ? w : cfg_.everyMs) + link_.random() % 5000;
}

void Reporter::handle() {
  if (!ready_ || engine_.writing()) return;
  // Con novedades se manda enseguida, salvo que el panel esté fallando.
  bool due = link_.millis() - from_ >= wait_ || (soon_ && !failures_);
  if (!due) return;
  soon_ = false;
  send();
}

}  // namespace sureota
