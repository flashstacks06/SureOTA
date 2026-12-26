// Avisa a un panel qué versión tiene este equipo y qué pasó con sus actualizaciones. Sin Arduino.
// Es solo informativo: si el panel no responde, las actualizaciones siguen igual.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "engine.h"

namespace sureota {

// Lo que cada plataforma debe dar.
class Link {
 public:
  virtual ~Link() {}
  virtual uint32_t millis() = 0;
  virtual uint32_t random() = 0;
  virtual bool loadSecret(std::string& s) = 0;  // false = no se pudo leer. Vacío = todavía no hay
  virtual bool saveSecret(const std::string& s) = 0;
  virtual int post(const std::string& url, const std::string& body, const std::string& secret, const std::string& code) = 0;
  virtual int rssi() { return 0; }  // 0 = no se sabe
  virtual uint32_t freeHeap() { return 0; }
};

struct ReportConfig {
  std::string url;             // dirección del panel: "https://panel.ejemplo.com"
  std::string code;            // código de registro del producto. Va en el firmware: no es secreto
  uint32_t everyMs = 300000;   // mínimo 30 s
};

class Reporter {
 public:
  Reporter(Engine& e, Link& l) : engine_(e), link_(l) {}
  Error begin(const ReportConfig& c);  // después de Engine::begin()
  void handle();                       // en loop(), DESPUÉS de Engine::handle()
  void now() { soon_ = true; }         // manda un aviso en el siguiente handle()
  int lastStatus() const { return status_; }  // último código HTTP; 0 = no se pudo conectar. 403 = hay que permitir el registro de nuevo

 private:
  struct Item {
    Event event;
    Error error;
    std::string version;
  };
  void send();
  std::string body() const;

  Engine& engine_;
  Link& link_;
  ReportConfig cfg_;
  std::string secret_, target_;
  std::vector<Item> queue_;
  bool ready_ = false, soon_ = false;
  uint32_t from_ = 0, wait_ = 0, failures_ = 0;
  int status_ = 0;
};

}  // namespace sureota
