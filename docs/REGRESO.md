# Prueba y regreso automático

![La versión nueva se confirma si funciona 30 segundos seguidos; si falla, regresa a la anterior y a la tercera falla se bloquea](img/prueba.svg)

Solo en ESP32. En ESP8266 y Pico `canRollback()` devuelve `false` y la versión nueva queda instalada desde el primer arranque.

## Cómo decide si la versión nueva funciona (ESP32)

Queda confirmada cuando, durante `stableMs` seguidos (30 s):

1. pudo descargar el manifiesto y encontrar en él una firma válida para este equipo, es decir, **todavía puede recibir otra actualización**; y
2. `healthy()` devuelve `true`, si la definiste. Pon ahí lo que para tu producto signifique «funciona».

Si no lo logra en `trialMs` (10 min), se regresa. También se regresa con **cualquier reinicio antes de confirmarse**, incluido un corte de luz; en ese caso lo vuelve a intentar, hasta `maxAttempts`.

- Si tu servidor está caído justo después de actualizar, los equipos se regresarán. Sube `trialMs` si te puede pasar.
- Sin `manifestUrl` ni `healthy`, o con `manualConfirm`, tienes que llamar a `confirm()`.
- Si `loop()` se traba, un reloj aparte reinicia al doble de `trialMs`. Ese último recurso no espera a `canInstall`.
- Mientras está a prueba no acepta otra actualización: pisaría el respaldo.

## Plazo, estado y reintentos

Con regreso automático y confirmación automática, `stableMs` debe ser menor que `trialMs` o `begin()` devuelve `BadConfig`. Deja margen para la primera consulta y la conexión. Al alcanzar el plazo, `confirm()` devuelve `Timeout`, incluso si `canInstall()` aplaza el reinicio. Sigue llamando a `handle()` para que pueda regresar.

Si `begin()` devuelve `Storage`, el motor suspende las consultas e instalaciones y no confirma una versión a prueba. Conserva las llamadas a `handle()` para vigilar el arranque. Recupera el almacenamiento antes de volver a iniciar. Durante una escritura, una prueba o un reinicio pendiente, `begin()` devuelve `Busy`, `OnTrial` o `RebootPending`, respectivamente, y conserva la configuración.

Al agotar los intentos por fallo de activación, se descarta la selección. Otro `install()` devuelve `NotReady`. Consulta de nuevo para conocer el bloqueo o encontrar una versión superior. Si `forgetFailures()` devuelve `Storage`, el bloqueo sigue vigente.

## Qué se ve en el equipo

Salida del [emulador](../test/qemu/probar.py) cuando se va la luz antes de confirmarse la versión nueva:

```text
ARRANQUE 1.0.0 prueba=0 inicio=ok
OFERTA ok
INSTALAR ok
ARRANQUE 1.1.0 prueba=1 inicio=ok
(corte de luz)
ARRANQUE 1.0.0 prueba=0 inicio=ok
REGRESO
OFERTA ok
INSTALAR ok
ARRANQUE 1.1.0 prueba=1 inicio=ok
CONFIRMADA
```

## Versiones bloqueadas

Tras `maxAttempts` fallas (3), el equipo rechaza esa versión **y todas las anteriores a ella** con `version_blocked`. Publica el arreglo con un número mayor. Para volver a permitirla en un equipo, llama a `forgetFailures()`.

## Qué poner en `healthy()`

Algo que falle si la versión nueva está rota, y que no dependa de un cliente o de la suerte:

```cpp
c.healthy = [] { return WiFi.status() == WL_CONNECTED && sensor.responde() && pantalla.lista(); };
```

Se llama en cada `handle()` mientras está a prueba, así que debe responder rápido.
