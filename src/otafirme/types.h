// Tipos compartidos. Sin Arduino.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace otafirme {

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
    case Error::UpToDate: return "al_dia";
    case Error::NoMatch: return "sin_paquete";
    case Error::NotInRollout: return "aun_no_toca";
    case Error::Blocked: return "version_bloqueada";
    case Error::NeedsNewer: return "falta_version_intermedia";
    case Error::OnTrial: return "a_prueba";
    case Error::RebootPending: return "falta_reiniciar";
    case Error::Busy: return "ocupado";
    case Error::NotReady: return "no_listo";
    case Error::BadConfig: return "configuracion";
    case Error::BadManifest: return "manifiesto_invalido";
    case Error::BadSignature: return "firma_invalida";
    case Error::ManifestTooBig: return "manifiesto_grande";
    case Error::Insecure: return "conexion_insegura";
    case Error::ClockNotSet: return "sin_hora";
    case Error::Connection: return "conexion";
    case Error::Http: return "http";
    case Error::Timeout: return "tiempo_agotado";
    case Error::Cancelled: return "cancelada";
    case Error::NoSpace: return "sin_espacio";
    case Error::Flash: return "flash";
    case Error::SizeMismatch: return "tamano";
    case Error::HashMismatch: return "huella";
    case Error::Activate: return "activacion";
    case Error::Storage: return "guardado";
  }
  return "?";
}

}  // namespace otafirme
