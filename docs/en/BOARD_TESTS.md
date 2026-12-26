# On-board tests

The automated tests use a simulated flash. This remains to be checked on each type of board before selling it. Keep the USB cable at hand.

- [ ] **Good update:** 1.0.0 → 1.1.0. `Confirmed` arrives and, after a restart, it is still on 1.1.0.
- [ ] **Bad signature:** change one letter of `payload` in the manifest. It does not install.
- [ ] **Altered `.bin`:** change one byte. It gives `huella` (hash) and stays on the previous version.
- [ ] **Power cut mid-download:** the previous version boots.
- [ ] **Wi-Fi drop mid-download:** the download continues.
- [ ] **HTTPS:** it works with the right certificate; with another one, it gives `conexion` (connection).
- [ ] **Watchdog:** it does not fire during the download.

ESP32 only:

- [ ] **Version that crashes on boot** (`abort()` in `setup()`): it goes back to the previous one and `Reverted` arrives.
- [ ] **Version that hangs** (`while (true) delay(1000);` in `loop()`, with a `trialMs` of 1 min): it goes back after 2 min.
- [ ] **Version without connection:** `trialMs` passes and it goes back.
- [ ] **No endless reinstalling:** the same bad version is tried 3 times and ends in `version_bloqueada` (blocked).
- [ ] **Power cut before being confirmed:** it goes back and installs it again.

ESP8266 only:

- [ ] The update works over HTTPS with your whole program loaded (watch `ESP.getFreeHeap()`).
- [ ] **Power cut during the first boot**, while copying: it finishes copying when power returns.
- [ ] **Bad hash:** the image is not activated even if it arrived complete.
