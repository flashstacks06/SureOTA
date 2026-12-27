// El mismo portal de SureOTAPortal.h sobre ESPAsyncWebServer (solo familia ESP32): SureOTAAsyncPortal portal(ota);
// portal.begin(web, "admin", "clave"); y en loop() portal.handle() EN LUGAR DE ota.handle().
// Necesita instalar aparte ESP32Async/ESPAsyncWebServer (LGPL-3.0), 3.12.1 o más nueva.
// Solo hay HTTP: úsalo en una red de confianza.
// Si el mismo sketch usa WebServer.h o SureOTAPortal.h, inclúyelos ANTES: al revés, HTTP_GET queda ambiguo.
//
// El servidor atiende en la tarea async_tcp y el motor no admite dos tareas a la vez, así que comparten un candado:
// - Durante una subida, onEvent, onProgress, feed y canInstall corren en async_tcp: que sean cortos y sin delay().
// - El candado no protege las llamadas directas a ota desde loop() (check, install, offer, abortWrite, begin...):
//   mientras el servidor esté encendido, no las hagas.
// - No lo combines todavía con SureOTAPanel: el panel guarda los avisos en una cola sin candado y aquí llegarían
//   desde otra tarea.
// - Mientras handle() descarga, las demás órdenes del navegador reciben 503 "busy"; /info y /status siguen respondiendo.
// Diferencia con SureOTAPortal: con firma, /upload exige antes un /manifest en este portal. Un paquete elegido con
// ota.offer() u ota.check() recibe "not_ready": así nunca se escribe en uno distinto al que se confirmó.
#pragma once

#if !defined(ARDUINO) || !defined(ESP32)
#error "SureOTAAsyncPortal.h solo funciona en la familia ESP32. En ESP8266 usa SureOTAPortal.h / SureOTAAsyncPortal.h is ESP32 only, use SureOTAPortal.h on ESP8266."
#else
#include <ESPAsyncWebServer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <atomic>

#include "SureOTA.h"
#include "sureota/portal_page.h"

class SureOTAAsyncPortal {
 public:
  // Los candados se crean aquí: handle() tiene que servir aunque begin() falle o no se llame.
  explicit SureOTAAsyncPortal(SureOTA& ota)
      : ota_(ota), lock_(xSemaphoreCreateMutexStatic(&lockMemory_)), textLock_(xSemaphoreCreateMutexStatic(&textMemory_)) {}
  SureOTAAsyncPortal(const SureOTAAsyncPortal&) = delete;
  SureOTAAsyncPortal& operator=(const SureOTAAsyncPortal&) = delete;

  // Sin contraseña no se enciende, salvo que se pida aquí ANTES de begin(). Cualquiera en la red podrá instalar.
  bool allowNoPassword = false;

  // Se pueden cambiar en cualquier momento, también desde un evento: no usan el candado del motor.
  void setEnabled(bool on) { enabled_ = on; }
  void setUrlMode(bool on) { urlMode_ = on; }
  void setFilesystemMode(bool on) { filesystem_ = on; }  // además hace falta allowFilesystem en la configuración
  void setTitle(const char* title) { setText(title_, title); }
  void setAccent(const char* cssColor) { setText(accent_, cssColor); }  // "#rrggbb"

  // Después de ota.begin() y antes de web.begin(). user y password deben seguir existiendo, igual que el portal.
  bool begin(AsyncWebServer& web, const char* user, const char* password, const char* path = "/update") {
    bool open = !password || !password[0];
    if (open ? !allowNoPassword : !user) return false;
    open_ = open;
    user_ = user;
    password_ = password;
    String p(path);
    // exact(): sin esto la ruta de la página se quedaría también con /info y /status.
    web.on(AsyncURIMatcher::exact(p), AsyncWebRequestMethod::HTTP_GET, [this](AsyncWebServerRequest* r) {
      if (get(r))
        r->send(200, "text/html", reinterpret_cast<const uint8_t*>(sureota::PORTAL_PAGE), sizeof(sureota::PORTAL_PAGE) - 1);
    });
    web.on(AsyncURIMatcher::exact(p + "/info"), AsyncWebRequestMethod::HTTP_GET, [this](AsyncWebServerRequest* r) { info(r); });
    // Sin candado, para que responda durante una descarga. portalStatus() solo lee el estado (atómico, y se escribe
    // después del error) y escalares alineados de 32 bits o menos: a lo mucho se ven un instante atrasados. Nunca
    // lee std::string del motor, que sí cambian durante un trabajo.
    web.on(AsyncURIMatcher::exact(p + "/status"), AsyncWebRequestMethod::HTTP_GET, [this](AsyncWebServerRequest* r) {
      if (get(r, urlMode())) r->send(200, "application/json", sureota::portalStatus(ota_).c_str());
    });
    web.on(AsyncURIMatcher::exact(p + "/url"), AsyncWebRequestMethod::HTTP_POST, [this](AsyncWebServerRequest* r) { url(r); });
    web.on(
        AsyncURIMatcher::exact(p + "/manifest"), AsyncWebRequestMethod::HTTP_POST,
        [this](AsyncWebServerRequest* r) { manifest(r); }, nullptr,
        [this](AsyncWebServerRequest* r, uint8_t* data, size_t len, size_t index, size_t total) {
          collect(r, data, len, index, total);
        });
    web.on(
        AsyncURIMatcher::exact(p + "/upload"), AsyncWebRequestMethod::HTTP_POST,
        [this](AsyncWebServerRequest* r) { finish(r); },
        [this](AsyncWebServerRequest* r, const String&, size_t index, uint8_t* data, size_t len, bool final) {
          receive(r, index, data, len, final);
        });
    return true;
  }

  // En loop(), en lugar de ota.handle(). También suelta las subidas abandonadas y reinicia tras instalar.
  void handle() {
    if (waiting_) vTaskDelay(1);  // deja pasar a quien espera: loop() volvería a tomar el candado antes que él
    Lock lock(lock_, portMAX_DELAY);
    uint32_t owner = owner_;
    if (owner && (abandoned_ == owner || millis() - lastChunk_ >= STALL_MS)) {
      owner_ = 0;
      ota_.abortWrite();
    }
    uint32_t until = holdUntil_;  // se lee antes que el reloj: la otra tarea puede alargar la espera
    if (holding_ && (int32_t)(millis() - until) >= 0) holding_ = false;
    // Sin llamar al motor no hay reinicio: así la respuesta alcanza a salir.
    if (!holding_) ota_.handle();
  }

 private:
  static const uint32_t STALL_MS = 20000;    // respaldo: el servidor ya cierra tras 3 s sin recibir nada
  static const uint32_t REPLY_MS = 2000;     // para que salga la respuesta antes de reiniciar
  static const uint32_t TRAILING_MS = 10000;  // lo que puede tardar en terminar de llegar el cuerpo
  static const uint32_t SHORT_MS = 100;      // una orden nueva: mejor "busy" que detener async_tcp
  static const uint32_t CHUNK_MS = 1000;     // a media subida perder un trozo la arruina: se espera un poco más
  static const size_t MAX_MANIFEST = 32768;  // el motor además aplica maxManifestBytes

  // Van en _tempObject, que la librería libera con free(): solo datos simples.
  struct Upload {
    uint32_t id;  // 0 = nunca fue dueña. No se usa el puntero de la petición: se puede repetir en otra.
    sureota::Error result;
    bool locked, finished, reboot;
  };
  struct Body {
    size_t got, size;
    char data[1];
  };

  class Lock {
   public:
    Lock(SemaphoreHandle_t m, TickType_t wait) : m_(m), ok_(xSemaphoreTake(m, wait) == pdTRUE) {}
    ~Lock() {
      if (ok_) xSemaphoreGive(m_);
    }
    explicit operator bool() const { return ok_; }

   private:
    SemaphoreHandle_t m_;
    bool ok_;
  };
  // El candado del motor desde async_tcp: espera acotada y avisa a handle() que hay alguien en la fila.
  class EngineLock {
   public:
    EngineLock(SureOTAAsyncPortal& p, uint32_t ms) : waiting_(p.waiting_), lock_((++p.waiting_, p.lock_), pdMS_TO_TICKS(ms)) {}
    ~EngineLock() { --waiting_; }
    explicit operator bool() const { return (bool)lock_; }

   private:
    std::atomic<int>& waiting_;
    Lock lock_;
  };

  void setText(std::string& to, const char* value) {
    Lock lock(textLock_, portMAX_DELAY);
    to = value ? value : "";
  }

  bool authorized(AsyncWebServerRequest* r) { return open_ || r->authenticate(user_, password_); }
  // La cabecera propia impide que otra página abierta en el navegador mande archivos con la sesión del usuario.
  static bool ownPage(AsyncWebServerRequest* r) {
    const AsyncWebHeader* h = r->getHeader("X-SureOTA");
    return h && h->value() == "1";
  }
  bool urlMode() { return urlMode_ && ota_.allowsUnsigned(); }
  bool allows(sureota::Image image) { return image == sureota::Image::Firmware || filesystem_; }

  // Toda ruta pasa por get() o post(). Cuando no dejan pasar, ya respondieron.
  bool get(AsyncWebServerRequest* r, bool on = true) {
    if (!authorized(r)) {
      r->requestAuthentication(AsyncAuthType::AUTH_BASIC);
      return false;
    }
    if (enabled_ && on) return true;
    r->send(404, "text/plain", "disabled");
    return false;
  }
  bool post(AsyncWebServerRequest* r, bool on = true) {
    if (authorized(r) && ownPage(r)) return get(r, on);
    r->send(403, "text/plain", "forbidden");
    return false;
  }

  static void reply(AsyncWebServerRequest* r, sureota::Error e) {
    r->send(e == sureota::Error::Ok ? 200 : 400, "text/plain", sureota::errorText(e));
  }
  static void busy(AsyncWebServerRequest* r) { r->send(503, "text/plain", sureota::errorText(sureota::Error::Busy)); }

  // /info tampoco usa el candado del motor: identidad y permisos solo los escribe ota.begin().
  void info(AsyncWebServerRequest* r) {
    if (!get(r)) return;
    sureota::PortalOptions o;
    o.urlMode = urlMode_;
    o.filesystem = filesystem_;
    o.open = open_;
    {
      Lock lock(textLock_, portMAX_DELAY);
      o.title = title_;
      o.accent = accent_;
    }
    r->send(200, "application/json", sureota::portalInfo(ota_, o).c_str());
  }

  void url(AsyncWebServerRequest* r) {
    if (!post(r, urlMode())) return;
    sureota::Image image;
    if (!sureota::portalTarget(r->arg("target").c_str(), image) || !allows(image)) return reply(r, sureota::Error::BadConfig);
    EngineLock lock(*this, SHORT_MS);
    if (!lock) return busy(r);
    reply(r, ota_.queueInstall(r->arg("url").c_str(), image));
  }

  // El cuerpo llega por partes y antes que la petición: se revisan los permisos antes de apartar memoria.
  void collect(AsyncWebServerRequest* r, const uint8_t* data, size_t len, size_t index, size_t total) {
    if (!index && !r->_tempObject) {
      if (!enabled_ || !authorized(r) || !ownPage(r) || !total || total > MAX_MANIFEST) return;
      Body* b = static_cast<Body*>(malloc(sizeof(Body) + total));
      if (!b) return;
      b->got = 0;
      b->size = total;
      r->_tempObject = b;
    }
    Body* b = static_cast<Body*>(r->_tempObject);
    if (!b || index != b->got || len > b->size - b->got) return;
    memcpy(b->data + index, data, len);
    b->got += len;
  }

  void manifest(AsyncWebServerRequest* r) {
    if (!post(r)) return;
    if (r->contentLength() > MAX_MANIFEST) return reply(r, sureota::Error::ManifestTooBig);
    Body* b = static_cast<Body*>(r->_tempObject);
    bool whole = b && b->got == b->size;
    sureota::Error e;
    sureota::Image image = sureota::Image::Firmware;
    {
      EngineLock lock(*this, SHORT_MS);
      if (!lock) return busy(r);
      e = ota_.offer(whole ? b->data : "", whole ? b->size : 0);
      // Busy: hay algo escribiéndose y lo ofrecido antes sigue valiendo.
      if (e != sureota::Error::Busy) offered_.clear();
      if (e == sureota::Error::Ok) {
        image = ota_.package().image;
        if (allows(image)) offered_ = ota_.package().sha256;
        else e = sureota::Error::BadConfig;
      }
    }
    if (e != sureota::Error::Ok) return reply(r, e);
    // La página pide confirmación antes de borrar archivos.
    r->send(200, "text/plain", image == sureota::Image::Filesystem ? "filesystem" : "firmware");
  }

  // Con el candado tomado, en el primer trozo y antes de tocar la flash.
  sureota::Error start(AsyncWebServerRequest* r) {
    if (owner_) return sureota::Error::Busy;
    sureota::Image image;
    bool target = sureota::portalTarget(r->arg("target").c_str(), image);
    uint32_t size = (uint32_t)strtoul(r->arg("size").c_str(), nullptr, 10);
    if (ota_.allowsUnsigned()) {
      if (!target || !allows(image)) return sureota::Error::BadConfig;
      return ota_.beginUpload(size, image);
    }
    // Con firma es el manifiesto el que dice qué se escribe.
    if (ota_.writing()) return sureota::Error::Busy;
    if (!ota_.hasPackage()) return sureota::Error::NotReady;
    const sureota::Package& p = ota_.package();
    if (!allows(p.image)) return sureota::Error::BadConfig;
    // Entre /manifest y /upload, la revisión periódica u otro navegador pudieron cambiar el paquete elegido. Si ahora
    // fuera de archivos, se borrarían antes de que la huella fallara.
    if (p.sha256 != offered_ || (r->hasArg("target") && (!target || image != p.image))) return sureota::Error::NotReady;
    if (r->hasArg("size") && size != p.size) return sureota::Error::SizeMismatch;
    return ota_.beginWrite();
  }

  void receive(AsyncWebServerRequest* r, size_t index, const uint8_t* data, size_t len, bool final) {
    Upload* u = static_cast<Upload*>(r->_tempObject);
    bool first = !u;
    if (first) {
      if (index) return;  // sin memoria en el primer trozo: nunca se empieza a la mitad
      u = static_cast<Upload*>(malloc(sizeof(Upload)));
      if (!u) return;
      *u = Upload{0, sureota::Error::Ok, false, false, false};
      r->_tempObject = u;
      if (!enabled_ || !authorized(r) || !ownPage(r)) {
        u->result = sureota::Error::Busy;
        return;
      }
    } else if (u->finished || u->result != sureota::Error::Ok) {
      // Solo se acepta el primer archivo. Lo demás aplaza un poco el reinicio para que salga la respuesta.
      if (u->reboot) hold(TRAILING_MS);
      return;
    }
    EngineLock lock(*this, first ? SHORT_MS : CHUNK_MS);
    if (!lock) {
      u->result = sureota::Error::Busy;
      u->locked = true;
      if (!first) abandoned_ = u->id;  // no se puede saltar un trozo: handle() la cancela
      return;
    }
    if (first) {
      u->result = start(r);
      if (u->result != sureota::Error::Ok) return;
      if (!++lastId_) ++lastId_;
      uint32_t id = u->id = lastId_;
      owner_ = id;
      r->onDisconnect([this, id] { release(id); });
    }
    if (u->id != owner_) {  // se venció y se canceló
      u->result = sureota::Error::Cancelled;
      return;
    }
    lastChunk_ = millis();
    if (!enabled_ || !allows(ota_.package().image)) {
      ota_.abortWrite();
      u->result = sureota::Error::Cancelled;
    } else {
      u->result = ota_.write(data, len);
      if (u->result == sureota::Error::Ok && final) {
        u->result = ota_.endWrite();
        u->finished = true;
        if (u->result == sureota::Error::Ok && ota_.rebootPending()) {
          u->reboot = true;
          hold(TRAILING_MS);
        }
      }
    }
    if (u->result != sureota::Error::Ok || u->finished) owner_ = 0;
  }

  void finish(AsyncWebServerRequest* r) {
    Upload* u = static_cast<Upload*>(r->_tempObject);
    if (u && u->reboot) hold(REPLY_MS);
    // El cuerpo terminó sin que terminara el archivo.
    if (u && u->result == sureota::Error::Ok && !u->finished) {
      release(u->id);
      u->result = sureota::Error::Cancelled;
    }
    if (!post(r)) return;
    if (!u) return reply(r, sureota::Error::NotReady);
    if (u->locked) return busy(r);
    reply(r, u->result);
  }

  // Cancela la subida `id` solo si todavía es la dueña. Si no se puede tomar el candado, la cancela handle().
  void release(uint32_t id) {
    if (!id || owner_ != id) return;
    EngineLock lock(*this, SHORT_MS);
    if (!lock) {
      abandoned_ = id;
    } else if (owner_ == id) {
      owner_ = 0;
      ota_.abortWrite();
    }
  }

  void hold(uint32_t ms) {
    holdUntil_ = millis() + ms;  // un solo valor: nunca se ve a medias
    holding_ = true;
  }

  SureOTA& ota_;
  StaticSemaphore_t lockMemory_, textMemory_;
  SemaphoreHandle_t lock_, textLock_;  // lock_: el motor, owner_, lastChunk_ y offered_. textLock_: título y color
  const char* user_ = nullptr;
  const char* password_ = nullptr;
  std::string title_, accent_, offered_;
  bool open_ = false;
  std::atomic<bool> enabled_{true}, urlMode_{false}, filesystem_{false}, holding_{false};
  std::atomic<uint32_t> owner_{0}, abandoned_{0}, holdUntil_{0};
  std::atomic<int> waiting_{0};
  uint32_t lastId_ = 0, lastChunk_ = 0;
};
#endif
