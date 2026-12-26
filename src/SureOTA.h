// SureOTA: actualizaciones por internet firmadas, con periodo de prueba y regreso automático.
#pragma once
#include "sureota/engine.h"
#include "sureota/util.h"

#if defined(ARDUINO) && (defined(ESP32) || defined(ESP8266))
#include "sureota/arduino.h"
#endif
