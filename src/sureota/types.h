// Tipos compartidos. Sin Arduino.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace sureota {

enum class Error : uint8_t {
  Ok = 0,
  UpToDate,         // no hay nada más nuevo para este equipo
  NoMatch,          // el manifiesto no trae nada para este producto/hardware/canal
  NotInRollout,     // hay versión nueva, pero a este equipo aún no le toca
  Blocked,          // esa versión ya falló demasiadas veces aquí
  NeedsNewer,       // primero hay que instalar una versión intermedia
  OnTrial,          // la versión actual sigue a prueba: no se acepta otra
  RebootPending,    // ya hay una instalada esperando el reinicio
  Busy,             // canInstall dijo que no, o ya hay una instalación en curso
  NotReady,         // falta begin(), o no hay paquete elegido
  BadConfig,        // identidad, llaves o dirección mal puestas
  BadManifest,      // el manifiesto no se entiende
  BadSignature,     // ninguna llave de confianza lo firmó
  ManifestTooBig,
  Insecure,         // la dirección no es segura y no se permitió expresamente
  ClockNotSet,      // ESP8266: falta la hora para comprobar el certificado (configTime)
  Connection,       // no se pudo conectar o se cortó
  Http,             // el servidor respondió un error (ver httpStatus())
  Timeout,
  Cancelled,
  NoSpace,
  Flash,            // no se pudo escribir la flash
  SizeMismatch,
  HashMismatch,
  Activate,         // la imagen llegó bien, pero el arranque la rechazó
  Storage,          // no se pudo guardar el estado
};

enum class Image : uint8_t { Firmware, Filesystem };

enum class Event : uint8_t {
  Available,   // hay versión nueva (package() la describe)
  NoUpdate,    // se revisó y no toca instalar nada (el Error dice por qué)
  Installing,  // va a empezar a escribir la flash
  Installed,   // escrita y verificada; falta reiniciar si es firmware
  Failed,      // no se pudo revisar o instalar
  Confirmed,   // la versión nueva pasó la prueba
  Reverted,    // la versión nueva falló y se regresó a la anterior
};

inline const char* errorText(Error e) {
  switch (e) {
    case Error::Ok: return "ok";
    case Error::UpToDate: return "up_to_date";
    case Error::NoMatch: return "no_match";
    case Error::NotInRollout: return "not_in_rollout";
    case Error::Blocked: return "version_blocked";
    case Error::NeedsNewer: return "needs_newer_version";
    case Error::OnTrial: return "on_trial";
    case Error::RebootPending: return "reboot_pending";
    case Error::Busy: return "busy";
    case Error::NotReady: return "not_ready";
    case Error::BadConfig: return "bad_config";
    case Error::BadManifest: return "bad_manifest";
    case Error::BadSignature: return "bad_signature";
    case Error::ManifestTooBig: return "manifest_too_big";
    case Error::Insecure: return "insecure_connection";
    case Error::ClockNotSet: return "clock_not_set";
    case Error::Connection: return "connection";
    case Error::Http: return "http";
    case Error::Timeout: return "timeout";
    case Error::Cancelled: return "cancelled";
    case Error::NoSpace: return "no_space";
    case Error::Flash: return "flash";
    case Error::SizeMismatch: return "size_mismatch";
    case Error::HashMismatch: return "hash_mismatch";
    case Error::Activate: return "activation";
    case Error::Storage: return "storage";
  }
  return "?";
}

}  // namespace sureota
