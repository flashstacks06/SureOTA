// Motor de actualizaciones. No conoce Arduino ni el ESP32: habla con el equipo por las interfaces de abajo.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "crypto.h"
#include "types.h"

namespace sureota {

// ---- Lo que cada plataforma debe dar -------------------------------------------------------------------------------

class Flash {
 public:
  virtual ~Flash() {}
  virtual size_t capacity(Image image) = 0;
  virtual bool begin(Image image, size_t size) = 0;
  virtual bool write(const uint8_t* data, size_t len) = 0;
  virtual bool finish() = 0;  // deja la imagen lista para arrancar. Solo se llama con tamaño y huella ya comprobados
  virtual void abort() = 0;
};

class Source {
 public:
  struct Opened {
    uint32_t offset = 0;  // desde qué byte manda el servidor (0 si ignoró el rango pedido)
    uint32_t total = 0;   // tamaño del archivo completo; 0 = no lo dijo
    int status = 0;       // código HTTP, si lo hay
  };
  virtual ~Source() {}
  virtual Error open(const std::string& url, uint32_t offset, Opened& out) = 0;
  virtual int read(uint8_t* buf, size_t max) = 0;  // >0 bytes; 0 = todavía nada; -1 = se terminó o se cortó
  virtual void close() = 0;
};

// Lo que se recuerda entre reinicios.
struct State {
  std::string hash;       // última imagen de firmware instalada que aún no se confirma
  uint8_t attempts = 0;   // cuántas veces se instaló
  bool trial = false;     // se instaló y falta saber si funcionó
  std::string version;    // versión de esa imagen
  std::string fsVersion;  // versión de los archivos (Image::Filesystem) instalados
};

// "huella|intentos|prueba|version|archivos"
std::string encodeState(const State& s);
bool decodeState(const std::string& v, State& s);

class Platform {
 public:
  virtual ~Platform() {}
  virtual uint32_t millis() = 0;
  virtual void sleep(uint32_t ms) = 0;
  virtual uint32_t random() = 0;
  virtual std::string deviceId() = 0;
  virtual bool load(State& s) = 0;
  virtual bool save(const State& s) = 0;
  virtual bool pendingVerify() = 0;  // el arranque dice que esta imagen está a prueba
  virtual bool canRollback() { return true; }  // ¿el arranque puede regresar a la versión anterior?
  virtual bool markValid() = 0;
  virtual void markInvalidAndRestart() = 0;
  virtual void restart() = 0;
};

// ---- Paquete y configuración ---------------------------------------------------------------------------------------

struct Package {
  // Firmado:
  std::string product, hardware, channel, version, sha256, minFrom, notes;
  Image image = Image::Firmware;
  uint32_t size = 0;
  // Sin firmar, para poder cambiarlos sin la llave (lo descargado se comprueba igual con la huella firmada):
  std::string url;
  uint8_t rollout = 100;
};

struct Config {
  const char* identity = nullptr;  // SUREOTA_ID("producto", "hardware", "1.2.3")
  std::vector<const char*> keys;   // llaves públicas de confianza (hasta 4)
  uint8_t minSignatures = 1;       // cuántas llaves DISTINTAS deben haber firmado
  bool allowUnsigned = false;      // SIN FIRMA (sin llaves): quien controle el servidor o la red puede instalar lo que quiera

  std::string manifestUrl;         // vacío: solo se usa con offer()
  std::string channel = "stable";
  std::string deviceId;            // vacío: el de la plataforma
#if defined(ESP8266)
  uint32_t maxManifestBytes = 4096;  // tiene poca memoria
#else
  uint32_t maxManifestBytes = 16384;
#endif

  uint32_t checkEveryMs = 6UL * 3600 * 1000;  // 0 = solo cuando se llame a check()
  uint32_t firstCheckMs = 15000;              // espera al arrancar
  uint8_t jitterPercent = 10;                 // para que no pregunten todos al mismo tiempo
  bool autoInstall = true;                    // false: solo avisa con Event::Available
  bool autoReboot = true;

  bool allowDowngrade = false;   // acepta versiones firmadas anteriores
  bool allowFilesystem = false;  // las imágenes de archivos NO tienen copia de respaldo

  uint8_t downloadRetries = 5;   // cortes seguidos que se toleran (cuenta de nuevo si avanza)
  uint32_t retryDelayMs = 2000;  // se duplica en cada intento, hasta 30 s
  uint32_t stallTimeoutMs = 20000;

  uint32_t trialMs = 10UL * 60 * 1000;  // si en este tiempo no se confirma, se regresa
  uint32_t stableMs = 30000;            // tiempo seguido funcionando para confirmarse
  bool manualConfirm = false;           // true: solo confirm() la confirma
  uint8_t maxAttempts = 3;              // fallas antes de bloquear esa versión y las anteriores

  std::function<bool()> healthy;     // ¿el equipo funciona bien? Se suma a la revisión automática
  std::function<bool()> canInstall;  // ¿se puede instalar o reiniciar ahora?
  std::function<bool()> cancelled;   // se consulta durante la descarga
  std::function<void()> feed;        // alimentar el watchdog en operaciones largas
  std::function<void(uint32_t done, uint32_t total)> onProgress;
  std::function<void(Event, Error)> onEvent;
};

// Estado de lo pedido con queueInstall().
enum class JobState : uint8_t { Idle, Queued, Installing, Done, Failed };

// ---- Motor ---------------------------------------------------------------------------------------------------------

class Engine {
 public:
  Engine(Platform& p, Flash& f, Source& s) : p_(p), flash_(f), src_(s) {}

  Error begin(const Config& c);
  void handle();  // en loop(): prueba, revisiones periódicas e instalación

  // Descarga el manifiesto y elige un paquete. No instala.
  Error check();
  // Lo mismo, con un manifiesto que llegó por otro medio (MQTT, BLE, tarjeta SD...).
  Error offer(const char* manifest, size_t len, const std::string& baseUrl = "");
  // Descarga e instala el paquete elegido.
  Error install();
  // Solo con allowUnsigned: baja e instala una dirección suelta, sin manifiesto. El servidor debe decir el tamaño.
  // Un firmware debe ser de este producto y hardware. Image::Filesystem pide además allowFilesystem y BORRA los archivos
  // que había: no hay copia de respaldo, ni siquiera si la descarga se corta.
  Error installFrom(const std::string& url, Image image = Image::Firmware);
  // Lo mismo, para pedirlo desde un servidor web: solo lo anota y lo hace el siguiente handle(). Avisa con eventos.
  Error queueInstall(const std::string& url, Image image = Image::Firmware);
  JobState jobState() const { return job_; }
  Error jobError() const { return jobError_; }  // por qué terminó en JobState::Failed

  // Instalar el paquete elegido con bytes que llegan por otro medio, en orden.
  Error beginWrite();
  // Solo con allowUnsigned: un firmware suelto, sin manifiesto. endWrite() exige que sea de este producto y hardware.
  // Con Image::Filesystem se aplica lo mismo que en installFrom(): borra los archivos que había.
  Error beginUpload(uint32_t size, Image image = Image::Firmware);
  Error write(const uint8_t* data, size_t len);
  Error endWrite();
  void abortWrite();

  Error confirm();                 // "esta versión funciona"
  void revert();                   // regresa a la anterior y reinicia (solo si está a prueba)
  void reboot() { p_.restart(); }  // para arrancar la que se acaba de instalar
  Error forgetFailures();          // vuelve a permitir una versión bloqueada

  // Un segundo aviso de eventos, además de onEvent. Lo usa el panel.
  void observe(std::function<void(Event, Error)> f) { observer_ = std::move(f); }

  const Package& package() const { return pkg_; }
  bool hasPackage() const { return selected_; }
  bool canRollback() { return p_.canRollback(); }
  bool allowsUnsigned() const { return cfg_.allowUnsigned; }
  bool allowsFilesystem() const { return cfg_.allowFilesystem; }
  size_t capacity(Image image = Image::Firmware) { return flash_.capacity(image); }  // lo más grande que cabe
  bool onTrial() const { return trial_; }
  bool rebootPending() const { return rebootPending_; }
  bool writing() const { return writing_; }
  uint32_t written() const { return done_; }
  uint32_t total() const { return total_; }  // tamaño de lo que se escribe o se escribió; 0 = aún no se sabe
  int httpStatus() const { return status_; }
  const std::string& version() const { return version_; }
  const std::string& product() const { return product_; }
  const std::string& hardware() const { return hardware_; }
  const std::string& deviceId() const { return deviceId_; }
  const std::string& channel() const { return cfg_.channel; }
  // Última versión instalada que no se ha confirmado (tras Reverted, la que falló). Vacía si no hay.
  std::string failedVersion() const { return st_.hash.empty() ? std::string() : st_.version; }

 private:
  Error offerInner(const char* manifest, size_t len, const std::string& baseUrl);
  Error fetchManifest(std::string& out);
  Error installInner();
  Error writeInner(const uint8_t* data, size_t len);
  Error endInner();
  Error looseAllowed(Image image) const;
  Error available();
  void runJob();
  void drop();             // descarta lo escrito, sin avisar
  Error report(Error e);   // Installed o Failed, una sola vez por cada Installing
  Error openWithRules(const std::string& url, uint32_t offset, Source::Opened& o);
  bool canInstall() { return !cfg_.canInstall || cfg_.canInstall(); }
  void feed() { if (cfg_.feed) cfg_.feed(); }
  void wait(uint32_t ms);
  void emit(Event e, Error err = Error::Ok) {
    if (observer_) observer_(e, err);
    if (cfg_.onEvent) cfg_.onEvent(e, err);
  }
  bool blocked(const Package& pkg) const;
  void findIdentity(const uint8_t* data, size_t len);
  bool trialExpired();
  void trialStep();
  void schedule(uint32_t ms);

  Platform& p_;
  Flash& flash_;
  Source& src_;
  Config cfg_;
  State st_;
  Package pkg_;
  Sha256 sha_;
  std::string product_, hardware_, version_, deviceId_;
  bool ready_ = false, selected_ = false, trial_ = false, rebootPending_ = false, writing_ = false;
  bool expired_ = false;
  bool proved_ = false;    // desde que arrancó ya logró leer un manifiesto con firma válida
  bool wasHealthy_ = false, revertedNotice_ = false, confirmedNotice_ = false;
  uint32_t trialStart_ = 0, healthySince_ = 0, nextFrom_ = 0, nextWait_ = 0, done_ = 0;
  int status_ = 0;
  bool upload_ = false, foreign_ = false;  // imagen suelta: identidad que trae el .bin
  bool owed_ = false;                      // se avisó Installing y falta el resultado
  uint32_t results_ = 0, total_ = 0, holdFrom_ = 0, hold_ = 0;
  // Atómico y escrito al final: queueInstall() puede llamarse desde otra tarea (servidor asíncrono).
  std::atomic<JobState> job_{JobState::Idle};
  Error jobError_ = Error::Ok;
  std::string jobUrl_;
  Image jobImage_ = Image::Firmware;
  std::string tail_, found_;
  std::function<void(Event, Error)> observer_;
};

// Porcentaje 0-99 que le toca a un equipo para una imagen. Siempre el mismo; cambia de una versión a otra.
uint8_t rolloutBucket(const std::string& deviceId, const std::string& sha256);

}  // namespace sureota

// Identidad del firmware. El texto queda dentro del .bin y la herramienta de firma lo lee de ahí: así la versión del
// manifiesto nunca puede ser distinta de la compilada.
#define SUREOTA_ID(product, hardware, version) "SUREOTA1|" product "|" hardware "|" version "|"
