#include "arduino.h"
#if defined(ESP32)
#include <Preferences.h>
#include <nvs.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_idf_version.h>
#include <esp_system.h>
#if ESP_IDF_VERSION_MAJOR >= 5
#include <esp_mac.h>
#endif
#include <esp_timer.h>

// Arduino confirma sola cada versión nueva al arrancar, antes de setup(). Con esto lo decide la librería.
// Debe estar en este archivo (el que toda app usa): sola en otro .cpp, el enlazador podría descartarla sin avisar.
extern "C" bool verifyRollbackLater() { return true; }

namespace sureota {

// ---- Flash ---------------------------------------------------------------------------------------------------------

size_t ArduinoFlash::capacity(Image image) {
  const esp_partition_t* p;
  if (image == Image::Firmware) {
    p = esp_ota_get_next_update_partition(nullptr);
    if (p == esp_ota_get_running_partition()) p = nullptr;
  } else {
    p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  }
  return p ? p->size : 0;
}

bool ArduinoFlash::begin(Image image, size_t size) {
  if (Update.isRunning()) Update.abort();
  return Update.begin(size, image == Image::Firmware ? U_FLASH : U_SPIFFS);
}

bool ArduinoFlash::write(const uint8_t* data, size_t len) { return Update.write(const_cast<uint8_t*>(data), len) == len; }
bool ArduinoFlash::finish() { return Update.end(); }
void ArduinoFlash::abort() { Update.abort(); }

// ---- Plataforma ----------------------------------------------------------------------------------------------------

uint32_t ArduinoPlatform::millis() { return ::millis(); }
void ArduinoPlatform::sleep(uint32_t ms) { ::delay(ms); }
uint32_t ArduinoPlatform::random() { return esp_random(); }

std::string ArduinoPlatform::deviceId() {
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  char s[13];
  snprintf(s, sizeof s, "%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return s;
}

// Todo en un solo valor, para que se guarde completo o no se guarde.
bool ArduinoPlatform::load(State& s) {
  // Solo una clave ausente equivale al primer arranque. Preferences::isKey
  // también devuelve false cuando la consulta de NVS falla.
  nvs_handle_t handle;
  if (nvs_open("sureota", NVS_READWRITE, &handle) != ESP_OK) return false;
  char value[107];  // 64 + 3 + 1 + 2 versiones de 17 + 4 separadores + terminador
  size_t size = sizeof value;
  esp_err_t result = nvs_get_str(handle, "estado", value, &size);
  nvs_close(handle);
  if (result == ESP_ERR_NVS_NOT_FOUND) return true;
  return result == ESP_OK && size > 1 && decodeState(std::string(value, size - 1), s);
}

bool ArduinoPlatform::save(const State& s) {
  std::string v = encodeState(s);
  Preferences p;
  if (!p.begin("sureota", false)) return false;
  bool ok = p.putString("estado", v.c_str()) == v.size();
  p.end();
  return ok;
}

bool ArduinoPlatform::pendingVerify() {
  esp_ota_img_states_t st;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
}

bool ArduinoPlatform::markValid() { return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK; }

void ArduinoPlatform::markInvalidAndRestart() {
  esp_ota_mark_app_invalid_rollback_and_reboot();
  esp_restart();  // solo llega aquí si lo anterior falló; reiniciar sin confirmar también regresa a la anterior
}

void ArduinoPlatform::restart() { esp_restart(); }

#ifdef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
bool ArduinoPlatform::canRollback() { return true; }
#else
bool ArduinoPlatform::canRollback() { return false; }
#endif

void ArduinoPlatform::armDeadline(uint32_t ms) {
  static bool armed = false;
  if (!armed) {
    // Si la versión a prueba se queda trabada y loop() ya no corre, este reloj reinicia y el arranque regresa a la anterior.
    esp_timer_create_args_t a = {};
    a.callback = [](void*) {
      if (ArduinoPlatform().pendingVerify()) esp_restart();
    };
    a.name = "sureota";
    esp_timer_handle_t t;
    if (esp_timer_create(&a, &t) == ESP_OK) armed = esp_timer_start_once(t, (uint64_t)ms * 1000) == ESP_OK;
  }
}

}  // namespace sureota

#endif
