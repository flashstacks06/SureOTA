// Página en el equipo para actualizar desde el navegador: SureOTAPortal portal(ota); portal.begin(web, "admin", "clave");
// Sin firma (allowUnsigned) se sube solo el .bin. Con llaves pide además el manifest.json: la contraseña no sustituye a la firma.
// Desde una dirección (setUrlMode) y la partición de archivos (setFilesystemMode) vienen apagados.
// Solo hay HTTP: úsalo en una red de confianza.
#pragma once
#include "SureOTA.h"
#include "sureota/portal_page.h"

#if defined(ARDUINO) && (defined(ESP32) || defined(ESP8266) || defined(SUREOTA_PICO))
#if defined(ESP8266)
#include <ESP8266WebServer.h>
using SureOTAWebServer = ESP8266WebServer;
#else
#include <WebServer.h>
using SureOTAWebServer = WebServer;
#endif

class SureOTAPortal {
 public:
  explicit SureOTAPortal(SureOTA& ota) : ota_(ota) {}

  // Sin contraseña no se enciende, salvo que se pida aquí ANTES de begin(). Cualquiera en la red podrá instalar.
  bool allowNoPassword = false;

  // Se pueden cambiar en cualquier momento. Apagado, las rutas no responden aunque alguien las llame a mano.
  void setEnabled(bool on) { enabled_ = on; }
  void setUrlMode(bool on) { opt_.urlMode = on; }
  void setFilesystemMode(bool on) { opt_.filesystem = on; }  // además hace falta allowFilesystem en la configuración
  void setTitle(const char* title) { opt_.title = title ? title : ""; }
  void setAccent(const char* cssColor) { opt_.accent = cssColor ? cssColor : ""; }  // "#rrggbb"

  // Después de ota.begin(). user y password deben seguir existiendo.
  // Usa collectHeaders(): si tu servidor ya junta otras cabeceras, agrega "X-SureOTA" a tu lista después.
  bool begin(SureOTAWebServer& web, const char* user, const char* password, const char* path = "/update") {
    bool open = !password || !password[0];
    if (open ? !allowNoPassword : !user) return false;
    opt_.open = open;
    web_ = &web;
    user_ = user;
    password_ = password;
    static const char* headers[] = {"X-SureOTA"};
    web.collectHeaders(headers, (size_t)1);
    String p(path);
    web.on(p, HTTP_GET, [this] {
      if (get()) web_->send_P(200, "text/html", sureota::PORTAL_PAGE);
    });
    web.on(p + "/info", HTTP_GET, [this] {
      if (get()) web_->send(200, "application/json", sureota::portalInfo(ota_, opt_).c_str());
    });
    web.on(p + "/status", HTTP_GET, [this] {
      if (get(urlMode())) web_->send(200, "application/json", sureota::portalStatus(ota_).c_str());
    });
    web.on(p + "/url", HTTP_POST, [this] {
      if (!post(urlMode())) return;
      sureota::Image image;
      if (!sureota::portalTarget(web_->arg("target").c_str(), image) || !allows(image)) return reply(sureota::Error::BadConfig);
      reply(ota_.queueInstall(web_->arg("url").c_str(), image));
    });
    web.on(p + "/manifest", HTTP_POST, [this] {
      if (!post()) return;
      String m = web_->arg("plain");
      sureota::Error e = ota_.offer(m.c_str(), m.length());
      if (e == sureota::Error::Ok && !allows(ota_.package().image)) e = sureota::Error::BadConfig;
      if (e != sureota::Error::Ok) return reply(e);
      // La página pide confirmación antes de borrar archivos.
      web_->send(200, "text/plain", ota_.package().image == sureota::Image::Filesystem ? "filesystem" : "firmware");
    });
    web.on(p + "/upload", HTTP_POST, [this] {
      if (!post()) return;
      reply(result_);
      result_ = sureota::Error::NotReady;
      delay(500);  // que la respuesta alcance a salir antes de que handle() reinicie
    }, [this] { receive(); });
    return true;
  }

 private:
  bool authorized() { return opt_.open || web_->authenticate(user_, password_); }
  // La cabecera propia impide que otra página abierta en el navegador mande archivos con la sesión del usuario.
  bool ownPage() { return web_->header("X-SureOTA") == "1"; }
  bool urlMode() { return opt_.urlMode && ota_.allowsUnsigned(); }
  bool allows(sureota::Image image) { return image == sureota::Image::Firmware || opt_.filesystem; }

  // Toda ruta pasa por get() o post(). Cuando no dejan pasar, ya respondieron.
  bool get(bool on = true) {
    if (!authorized()) {
      web_->requestAuthentication();
      return false;
    }
    if (enabled_ && on) return true;
    web_->send(404, "text/plain", "disabled");
    return false;
  }
  bool post(bool on = true) {
    if (authorized() && ownPage()) return get(on);
    web_->send(403, "text/plain", "forbidden");
    return false;
  }

  void reply(sureota::Error e) { web_->send(e == sureota::Error::Ok ? 200 : 400, "text/plain", sureota::errorText(e)); }

  sureota::Error start() {
    if (ota_.allowsUnsigned()) {
      sureota::Image image;
      if (!sureota::portalTarget(web_->arg("target").c_str(), image) || !allows(image)) return sureota::Error::BadConfig;
      return ota_.beginUpload((uint32_t)strtoul(web_->arg("size").c_str(), nullptr, 10), image);
    }
    // Con firma es el manifiesto el que dice qué se escribe.
    if (ota_.hasPackage() && !allows(ota_.package().image)) return sureota::Error::BadConfig;
    return ota_.beginWrite();
  }

  void receive() {
    HTTPUpload& u = web_->upload();
    if (u.status == UPLOAD_FILE_START) {
      result_ = enabled_ && authorized() && ownPage() ? start() : sureota::Error::Busy;
    } else if (result_ != sureota::Error::Ok) {
      return;
    } else if (u.status == UPLOAD_FILE_ABORTED || !enabled_ || !allows(ota_.package().image)) {
      ota_.abortWrite();
      result_ = sureota::Error::Cancelled;
    } else if (u.status == UPLOAD_FILE_WRITE) {
      result_ = ota_.write(u.buf, u.currentSize);
    } else if (u.status == UPLOAD_FILE_END) {
      result_ = ota_.endWrite();
    }
  }

  SureOTA& ota_;
  SureOTAWebServer* web_ = nullptr;
  const char* user_ = nullptr;
  const char* password_ = nullptr;
  sureota::PortalOptions opt_;
  bool enabled_ = true;
  sureota::Error result_ = sureota::Error::NotReady;
};
#endif
