#include "arduino.h"
#if defined(ARDUINO) && defined(SUREOTA_PICO)
#include <PicoOTA.h>

#include <algorithm>
#include <cctype>
#include <cstring>

extern uint8_t _FS_start, _FS_end;  // dónde quedó LittleFS en este firmware

namespace sureota {

// ---- Flash ---------------------------------------------------------------------------------------------------------
// Como el ESP8266, no tiene dos copias: la nueva se guarda en LittleFS y al reiniciar el arranque la copia encima de la
// actual. No se usa Update: Update.end() dice que sí aunque no haya podido escribir la orden de instalación.

static const char IMAGE_FILE[] = "firmware.bin";
static const size_t MARK = 0x2fe0;  // ahí empiezan los datos que el enlazador deja para el arranque

// Igual que el estado: nunca se formatea. En una placa nueva el sketch llama a LittleFS.begin() antes de ota.begin().
static bool mount() {
  LittleFS.setConfig(LittleFSConfig(false));  // si ya está montado no cambia nada
  return LittleFS.begin();
}

// Solo firmware: escribir una imagen de archivos encima de LittleFS borraría el estado de SureOTA y el lugar donde se
// prepara la siguiente actualización, sin copia de respaldo. Por eso su capacidad es 0.
size_t ArduinoFlash::capacity(Image image) {
  FSInfo info;
  if (image != Image::Firmware || !mount() || !LittleFS.info(info)) return 0;
  size_t block = info.blockSize, free = info.totalBytes > info.usedBytes ? info.totalBytes - info.usedBytes : 0;
  File old = LittleFS.open(IMAGE_FILE, "r");
  if (old) free += (old.size() + block - 1) / block * block;  // la de la vez pasada se reemplaza
  old.close();
  // Se deja libre para el estado, el secreto del panel, la orden de instalación y lo que LittleFS usa por dentro.
  size_t reserve = 8 * block + free / 256;
  if (free <= reserve) return 0;
  // El arranque no revisa el tamaño: una imagen más grande que el hueco del programa pisaría LittleFS.
  return std::min<size_t>(free - reserve, (uintptr_t)&_FS_start - XIP_BASE);
}

bool ArduinoFlash::begin(Image image, size_t size) {
  abort();
  if (!size || size > capacity(image)) return false;
  // Lo de una vez anterior: la orden primero, para que nunca apunte a un archivo a medio escribir.
  LittleFS.remove(_OTA_COMMAND_FILE);
  LittleFS.remove(IMAGE_FILE);
  size_ = (uint32_t)size;
  done_ = 0;
  memset(head_, 0, sizeof head_);
  memset(mark_, 0, sizeof mark_);
  file_ = LittleFS.open(IMAGE_FILE, "w");
  return (bool)file_;
}

// Copia al búfer `out` (que corresponde a la posición `from` de la imagen) lo que traiga este trozo.
static void keep(uint8_t* out, size_t size, size_t from, const uint8_t* data, size_t len, size_t at) {
  size_t a = std::max(from, at), b = std::min(from + size, at + len);
  if (a < b) memcpy(out + (a - from), data + (a - at), b - a);
}

bool ArduinoFlash::write(const uint8_t* data, size_t len) {
  if (!file_ || !len || len > size_ - done_) return false;
  keep(head_, sizeof head_, 0, data, len, done_);
  keep(mark_, sizeof mark_, MARK, data, len, done_);
  done_ += (uint32_t)len;
  return file_.write(data, len) == len;
}

// CRC-32 que la ROM del RP2040 exige en los primeros 256 bytes.
static bool hasBoot2(const uint8_t* d) {
  uint32_t crc = 0xffffffff;
  for (int i = 0; i < 252; i++) {
    crc ^= (uint32_t)d[i] << 24;
    for (int b = 0; b < 8; b++) crc = (crc << 1) ^ (crc & 0x80000000 ? 0x04c11db7 : 0);
  }
  uint32_t stored;
  memcpy(&stored, d + 252, 4);
  return crc == stored;
}

// Sin regreso automático, instalar algo que no arranca obliga a ir por cable. Se rechaza lo que se puede reconocer.
bool ArduinoFlash::fits() const {
  if (size_ <= MARK + sizeof mark_) return false;
#if defined(PICO_RP2040)
  if (!hasBoot2(head_)) return false;  // un .uf2, una imagen de ESP o de RP2350
#else
  static const uint8_t block[] = {0xd3, 0xde, 0xff, 0xff};  // marca de imagen del RP2350
  if (hasBoot2(head_) || std::search(head_, head_ + sizeof head_, block, block + 4) == head_ + sizeof head_) return false;
#endif
  // Los núcleos nuevos marcan el chip y su arranque no instala una imagen sin la marca.
  uint16_t mine = *reinterpret_cast<const uint16_t*>(XIP_BASE + MARK), theirs;
  memcpy(&theirs, mark_, 2);
  if (mine && theirs != mine) return false;
  // Con LittleFS en otro lugar (otro board_build.filesystem_size) la nueva perdería el estado y no podría actualizarse.
  uint32_t fs[2];
  memcpy(fs, mark_ + 0x10, sizeof fs);
  return fs[0] == (uint32_t)(uintptr_t)&_FS_start && fs[1] == (uint32_t)(uintptr_t)&_FS_end;
}

bool ArduinoFlash::finish() {
  if (!file_ || done_ != size_ || !fits()) return false;
  file_.close();  // no avisa si falló: se vuelve a abrir y se mide
  File f = LittleFS.open(IMAGE_FILE, "r");
  bool ok = f && f.size() == size_;
  f.close();
  if (!ok) return false;
  picoOTA.begin();
  if (!picoOTA.addFile(IMAGE_FILE) || !picoOTA.commit()) return false;
  File c = LittleFS.open(_OTA_COMMAND_FILE, "r");
  ok = c && c.size() == sizeof(OTACmdPage);
  c.close();
  if (ok) size_ = 0;  // ya quedó lista: un abort() posterior no la toca
  return ok;
}

// Primero la orden: con una vigente, un corte de luz instalaría un archivo a medias. Después se libera el espacio.
void ArduinoFlash::abort() {
  if (!size_) return;  // nada empezado
  size_ = 0;
  file_.close();
  LittleFS.remove(_OTA_COMMAND_FILE);
  LittleFS.remove(IMAGE_FILE);
}

// ---- Plataforma ----------------------------------------------------------------------------------------------------

uint32_t ArduinoPlatform::millis() { return ::millis(); }
void ArduinoPlatform::sleep(uint32_t ms) { ::delay(ms); }
uint32_t ArduinoPlatform::random() { return rp2040.hwrand32(); }

std::string ArduinoPlatform::deviceId() {
  std::string id = rp2040.getChipID();  // número único de la flash
  for (char& c : id) c = (char)tolower((unsigned char)c);
  return id;
}

// No hay NVS: el estado va en un archivo de LittleFS. Nunca se formatea: si no está listo, no se guarda nada.
static const char STATE_FILE[] = "/sureota.txt", STATE_TMP[] = "/sureota.tmp";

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
void ArduinoPlatform::markInvalidAndRestart() { restart(); }
// reboot() solo programa el reinicio: se espera para no seguir ejecutando.
void ArduinoPlatform::restart() {
  rp2040.reboot();
  for (;;) ::delay(10);
}
void ArduinoPlatform::armDeadline(uint32_t) {}

}  // namespace sureota
#endif
