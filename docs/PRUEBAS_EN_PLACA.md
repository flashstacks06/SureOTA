# Pruebas en placa

Las pruebas automáticas usan una flash simulada. Esto falta comprobarlo en cada tipo de placa antes de venderla. Ten el cable USB a la mano.

- [ ] **Actualización buena:** 1.0.0 → 1.1.0. Llega `Confirmed` y, al reiniciar, sigue en 1.1.0.
- [ ] **Firma mala:** cambia una letra de `payload` en el manifiesto. No se instala.
- [ ] **`.bin` alterado:** cambia un byte. Da `hash_mismatch` y sigue en la versión anterior.
- [ ] **Corte de luz a media descarga:** arranca la versión anterior.
- [ ] **Corte de Wi-Fi a media descarga:** la descarga continúa.
- [ ] **HTTPS:** con el certificado correcto funciona; con otro, da `connection`.
- [ ] **Watchdog:** no se dispara durante la descarga.

Solo ESP32:

- [ ] **Versión que falla al arrancar** (`abort()` en `setup()`): regresa a la anterior y llega `Reverted`.
- [ ] **Versión trabada** (`while (true) delay(1000);` en `loop()`, con `trialMs` de 1 min): a los 2 min regresa.
- [ ] **Versión sin conexión:** pasa `trialMs` y regresa.
- [ ] **Sin reinstalación sin fin:** la misma versión mala se intenta 3 veces y queda en `version_blocked`.
- [ ] **Corte de luz antes de confirmarse:** regresa y la vuelve a instalar.

Solo ESP8266:

- [ ] La actualización funciona con HTTPS y todo tu programa cargado (vigila `ESP.getFreeHeap()`).
- [ ] **Corte de luz durante el primer arranque**, mientras copia: termina de copiar al volver la luz.
- [ ] **Hash malo:** no se activa la imagen aunque haya llegado completa.
