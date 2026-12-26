// OtaFirme: actualizaciones por internet firmadas, con periodo de prueba y regreso automático.
#pragma once
#include "otafirme/engine.h"
#include "otafirme/util.h"

#if defined(ARDUINO) && (defined(ESP32) || defined(ESP8266))
#include "otafirme/arduino.h"
#endif
