#if defined(ESP8266) && defined(ARDUINO)
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#include <Updater.h>
#include <flash_hal.h>

#include "arduino.h"

namespace otafirme {

// ---- Flash ---------------------------------------------------------------------------------------------------------
// El ESP8266 no tiene dos copias: guarda la nueva en el espacio libre y al reiniciar la copia encima de la actual.

size_t ArduinoFlash::capacity(Image image) {
  return image == Image::Firmware ? (ESP.getFreeSketchSpace() & ~(size_t)(FLASH_SECTOR_SIZE - 1)) : FS_PHYS_SIZE;
}

bool ArduinoFlash::begin(Image image, size_t size) {
  if (Update.isRunning()) abort();
  fs_ = image == Image::Filesystem;
  if (fs_) LittleFS.end();
  left_ = (uint32_t)size;
  return Update.begin(size, fs_ ? U_FS : U_FLASH);
}

bool ArduinoFlash::write(const uint8_t* data, size_t len) {
  if (!len || len > left_) return false;
  left_ -= (uint32_t)len;
  if (!left_) last_ = data[--len];
  return !len || Update.write(const_cast<uint8_t*>(data), len) == len;
}

bool ArduinoFlash::finish() {
  if (left_ || !Update.isRunning()) return false;
  return Update.write(&last_, 1) == 1 && Update.end();
}

// Incompleta siempre (falta al menos el último byte), así que end() la descarta.
void ArduinoFlash::abort() {
  if (Update.isRunning() && !Update.isFinished()) Update.end();
}

// ---- Plataforma ----------------------------------------------------------------------------------------------------

uint32_t ArduinoPlatform::millis() { return ::millis(); }
void ArduinoPlatform::sleep(uint32_t ms) { ::delay(ms); }
uint32_t ArduinoPlatform::random() { return ESP.random(); }

std::string ArduinoPlatform::deviceId() {
  uint8_t mac[6] = {};
  WiFi.macAddress(mac);
  char s[13];
  snprintf(s, sizeof s, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return s;
}

// No hay NVS: el estado va en un archivo de LittleFS. Nunca se formatea: si no está listo, no se guarda nada.
static const char STATE_FILE[] = "/otafirme.txt", STATE_TMP[] = "/otafirme.tmp";

static bool mount() {
  LittleFS.setConfig(LittleFSConfig(false));  // si ya está montado no cambia nada
  return LittleFS.begin();
}

bool ArduinoPlatform::load(State& s) {
  if (!mount()) return false;
  File f = LittleFS.open(STATE_FILE, "r");
  if (!f) return true;
  std::string v = f.readString().c_str();
  f.close();
  return decodeState(v, s);
}

bool ArduinoPlatform::save(const State& s) {
  if (!mount()) return false;
  std::string v = encodeState(s);
  File f = LittleFS.open(STATE_TMP, "w");
  if (!f) return false;
  bool ok = f.write((const uint8_t*)v.data(), v.size()) == v.size();
  f.close();
  return ok && LittleFS.rename(STATE_TMP, STATE_FILE);
}

bool ArduinoPlatform::canRollback() { return false; }
bool ArduinoPlatform::pendingVerify() { return false; }
bool ArduinoPlatform::markValid() { return true; }
void ArduinoPlatform::markInvalidAndRestart() { ESP.restart(); }
void ArduinoPlatform::restart() { ESP.restart(); }
void ArduinoPlatform::armDeadline(uint32_t) {}

}  // namespace otafirme
#endif
