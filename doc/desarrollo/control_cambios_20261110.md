# Control de Cambios — v20261110

**Versión:** 20261110
**Estado:** en curso
**Versión anterior liberada:** ninguna

---

## Resumen

| # | Cambio | Tipo | Requiere acción al instalar |
|---|--------|------|-----------------------------|
| 1 | El módulo de clima envía temperatura y humedad a un servidor de mensajes | Nueva funcionalidad | No |
| 2 | Cada reporte de clima incluye la hora de envío tomada del servicio de KOPE | Nueva funcionalidad | No |
| 3 | Al despertar envía un report y una notificación de clima, y después se duerme | Mejora | No |

---

## 1. El módulo de clima envía temperatura y humedad a un servidor de mensajes

**Tipo:** Nueva funcionalidad · **Fecha:** 10/11/2026

**Situación anterior:** El módulo medía temperatura y humedad y solo las mostraba en el puerto serial, conectado a un computador. Nadie fuera de ese cable podía ver las lecturas.

**Qué cambia:** El módulo se conecta a la red WiFi configurada y publica un mensaje con el identificador del dispositivo, la temperatura y la humedad. El mensaje queda en el servidor `broker.hivemq.com`, en el tópico de clima indicado en la configuración. Si no hay red o el servidor no responde, la medición sigue viéndose en el puerto serial. El ritmo de encendido y apagado está en el punto 3.

**Efecto para la operación:** Quien esté suscrito a ese tópico recibe las lecturas sin estar conectado al módulo. El servidor es público: cualquiera que conozca el tópico puede leer los mensajes. El identificador publicado es `lto-monitor-clima`.

---

## 2. Cada reporte de clima incluye la hora de envío tomada del servicio de KOPE

**Tipo:** Nueva funcionalidad · **Fecha:** 10/11/2026

**Situación anterior:** El mensaje de clima no decía a qué hora se había enviado. El módulo no consultaba una hora de referencia.

**Qué cambia:** Al conectarse a la red, el módulo consulta la hora en el servicio de KOPE. La vuelve a consultar justo antes de la medición y agrega el dato `datetime` al mensaje, con fecha y hora juntas (por ejemplo `2026-11-14 17:15:08`). Si no hay internet o esa consulta falla, `datetime` queda en `null` y el mensaje se publica igual.

**Efecto para la operación:** Quien lee el tópico ve la hora de envío según [api.kope.cl](https://api.kope.cl/api/getDateTime), no según un reloj interno del módulo. Sin respuesta de ese servicio el mensaje llega con `datetime` en `null`. La medición sigue viéndose en el puerto serial.

---

## 3. Al despertar envía un report y una notificación de clima, y después se duerme

**Tipo:** Mejora · **Fecha:** 14/11/2026

**Situación anterior:** El módulo permanecía encendido 5 minutos y, en esa ventana, repetía el envío de clima cada 60 segundos. Después se apagaba el tiempo configurado.

**Qué cambia:** Al despertar conecta la red, abre la sesión de mensajes, publica un JSON de despertar en su tópico y después una sola medición de clima. Los dos mensajes viajan con QoS 2: el módulo espera la confirmación del servidor de cada uno antes de apagarse. Enseguida entra en deep sleep durante los minutos configurados. Si no hay red o el servidor no responde, lo deja en el puerto serial y se duerme igual, sin quedarse reintentando. Si el despertar falla, igual intenta la medición.

**Efecto para la operación:** Cada despertar produce como máximo un report y una lectura. Durante el deep sleep el módulo no está en la red. Quien espere una lectura continua va a ver el hueco de los minutos apagado.

---

## 4. La configuración puede llegar por MQTT y queda guardada en el equipo

**Tipo:** Nueva funcionalidad · **Fecha:** 14/11/2026

**Situación anterior:** La red, los tópicos y el tiempo de sueño solo se cambiaban regrabando el firmware.

**Qué cambia:** Los tópicos quedan armados como `cl/kope/iot/lto/<deviceId>/report`, `.../reading` y `.../config`. Después de publicar el despertar y la medición, el módulo se suscribe a `config` y revisa si hay un mensaje retenido. Actualiza solo los campos que trae, los guarda en la memoria permanente y se duerme. El reporte de ese despertar ya salió con la configuración anterior. La red y el broker nuevos se usan al despertar siguiente. Si `sleepMin` vino en el mensaje, ese valor manda en el sueño que empieza enseguida. Si la red o el broker guardados no responden, ese despertar reintenta una vez con los valores grabados en el firmware.

**Efecto para la operación:** Un cambio de configuración sobrevive al apagado. Quien deja el mensaje retenido en el tópico de configuración se lo entrega al módulo al final de un despertar, después de las dos publicaciones.

---

## Referencias

No hay pauta de instalación: la actualización se aplica con el flasheo habitual del firmware.
