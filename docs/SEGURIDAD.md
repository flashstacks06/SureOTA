# Seguridad

Protege contra alguien que controle tu servidor, tu red o tu dominio: sin la llave privada no puede instalar nada. **No** protege contra:

- Quien robe tu llave privada y su contraseña.
- Quien tenga el equipo en la mano y lo grabe por USB. Para eso están Secure Boot y el cifrado de flash del ESP32, que SureOTA no activa.
- Quien controle el servidor y decida *no* ofrecer una versión, o cambie el porcentaje o la dirección, que no van firmados.

## Buenas costumbres

- Una llave por producto. Contraseña larga y copia de respaldo fuera de la computadora.
- Nunca subas la llave privada al repositorio, al servidor ni a un servicio de CI.
- Usa HTTPS con `caCert`. Sin él la firma sigue protegiendo, pero cualquiera en la red ve qué versión descargas y las cabeceras que mandes.
- `allowDowngrade` permite reinstalar una versión vieja con fallas ya conocidas. Déjalo apagado en producción.
- El `.bin` **no va cifrado**: quien lo descargue puede leerlo. No pongas dentro contraseñas ni llaves de servicios.

## Reportar una falla

No abras un *issue* público con los detalles. Usa **Security → Report a vulnerability** en GitHub si está disponible, o abre un *issue* que solo pida un contacto privado.

## Sin firma

`c.allowUnsigned = true` (sin `keys`), `new --unsigned` y `sign --unsigned` desactivan la comprobación de firma. Solo pasa si lo pides.

Sin firma, quien controle el servidor, o la red si usas `http://`, **puede instalar cualquier firmware** en tus equipos. El SHA-256 solo detecta descargas dañadas. Sirve para aprender y probar en tu red; si lo usas fuera de ella, usa HTTPS con `caCert`.

Para pasar a firmado: crea una llave, ponla en `c.keys`, quita `allowUnsigned` y publica esa versión con `sign --key`. Los equipos sin llaves la instalan y desde ahí exigen firma. El ESP8266 no puede regresar, así que pruébalo primero en una placa.

## Portal en el equipo

`SureOTAPortal` usa HTTP: en una red ajena pueden ver la contraseña. Sin firma, quien la tenga puede instalar cualquier firmware; con llaves, la firma se exige igual. Instalar desde una dirección, escribir archivos y entrar sin contraseña vienen apagados.
