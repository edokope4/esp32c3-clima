# Contrato JSON y tópicos

Contrato de los mensajes MQTT del monitor de clima. El prefijo de fábrica es `cl/kope/iot/lto`. El último tramo antes del tipo de mensaje es el `deviceId`. En los ejemplos se usa `LTO-000-001`.

Los tres tópicos salen de la misma fórmula: `cl/kope/iot/lto/<deviceId>/status`, `.../data` y `.../config`. Cambiar `deviceId` cambia los tres. El identificador nuevo se usa en el despertar siguiente, porque el status de este ciclo ya salió.

| Tópico | Quién lo publica | QoS | Retain | Función |
| --- | --- | --- | --- | --- |
| `cl/kope/iot/lto/LTO-000-001/status` | El dispositivo | 2 | No | Despertar: identidad, causa, hora, sueño y batería. El objeto `config` solo va si se pidió con `report=full`. |
| `cl/kope/iot/lto/LTO-000-001/data` | El dispositivo | 2 | No | Mediciones. Lista de sensores con modelo, papel y datos. |
| `cl/kope/iot/lto/LTO-000-001/config` | El sistema central | 2 | Sí | Configuración retenida. El dispositivo la lee al final del despertar. |

Suscripciones útiles:

- Un dispositivo: `cl/kope/iot/lto/LTO-000-001/#`
- Todos los status del lugar: `cl/kope/iot/lto/+/status`
- Todas las mediciones del lugar: `cl/kope/iot/lto/+/data`

Orden de cada despertar: conectar, publicar `status`, publicar `data`, suscribirse a `config`, esperar hasta 3 segundos el mensaje retenido, guardar lo que corresponda y dormir. Un `config` inválido no impide que este despertar ya haya publicado sus datos.

`battery` viaja en el `status` como número con un decimal (porcentaje de 0.0 a 100.0). Mientras no haya medición de carga, el firmware lo publica en `0.0`.

## Status

Por defecto el status es corto (sin el objeto `config`):

```json
{
  "v": 1,
  "deviceId": "LTO-000-001",
  "mac": "9ccc017e19d8",
  "event": "wake",
  "cause": "timer",
  "datetime": "2026-11-17 21:46:21",
  "sleepMin": 30,
  "battery": 0.0
}
```

Si el config retenido pide `"report":"full"`, el dispositivo publica un status completo en el mismo ciclo (después de aplicar el config). Ese pedido se consume una sola vez aunque el mensaje siga retenido:

```json
{
  "v": 1,
  "deviceId": "LTO-000-001",
  "mac": "9ccc017e19d8",
  "event": "wake",
  "cause": "timer",
  "datetime": "2026-11-17 21:46:21",
  "sleepMin": 30,
  "battery": 0.0,
  "config": {
    "deviceId": "LTO-000-001",
    "role": "node",
    "wifiSsid": "mi-red",
    "wifiPasswordSet": true,
    "mqttBroker": "broker.hivemq.com",
    "mqttPort": 1883,
    "mqttUser": "",
    "mqttPasswordSet": false,
    "topicData": "cl/kope/iot/lto/LTO-000-001/data",
    "topicStatus": "cl/kope/iot/lto/LTO-000-001/status",
    "clientId": "esp32c3-lto-000",
    "sleepMin": 30,
    "timeUrl": "https://api.kope.cl/api/getDateTime"
  }
}
```

Sin hora, `datetime` queda en JSON `null` y el mensaje se publica igual, con el resto de los campos presentes.

`cause` vale `timer` si salió del deep sleep programado, o `powerOn` si fue alimentación o reset. `mac` son 12 dígitos hexadecimales en minúsculas, sin separadores. `clientId` en el JSON es el prefijo guardado. En el cable, el cliente MQTT es ese prefijo más un guion y los últimos cuatro dígitos hexadecimales del MAC, por ejemplo `esp32c3-lto-000-19D8`.

## Data

```json
{
  "v": 1,
  "deviceId": "LTO-000-001",
  "event": "data",
  "datetime": "2026-11-17 21:46:24",
  "sensors": [
    {
      "type": "temp-humidity-sensor",
      "sensorModel": "DHT22",
      "role": "ambient",
      "data": {
        "temp": 21.0,
        "humi": 57.6
      }
    },
    {
      "type": "temp-humidity-sensor",
      "sensorModel": "DHT22",
      "role": "outdoor",
      "data": {
        "temp": 18.4,
        "humi": 63.1
      }
    }
  ]
}
```

Con un solo sensor, la lista tiene un elemento. Sin hora:

```json
{"v":1,"deviceId":"LTO-000-001","event":"data","datetime":null,"sensors":[{"type":"temp-humidity-sensor","sensorModel":"DHT22","role":"ambient","data":{"temp":21.0,"humi":57.6}}]}
```

`type` es la capacidad lógica del sensor (`temp-humidity-sensor` para DHT11/DHT22 y equivalentes). `sensorModel` es el chip. `temp` en grados Celsius y `humi` en porcentaje, con un decimal. Si un sensor no responde, se omite de la lista. Si ninguno responde, el mensaje no se publica.

## Configuración

El mensaje va retenido. `v` tiene que ser `1` y `event` tiene que ser `"config"`. Si falta alguna de esas dos, o el valor no coincide, el mensaje entero se descarta.

Solo cambian las claves presentes. Las que no vienen se quedan como están guardadas. Omitir un campo no lo borra.

Sueño de 2 minutos:

```json
{"v":1,"event":"config","sleepMin":2}
```

Pedir un status completo una vez (el dispositivo lo publica en el mismo despertar y no lo repite mientras el retained sea el mismo):

```json
{"v":1,"event":"config","report":"full"}
```

Identificador:

```json
{"v":1,"event":"config","deviceId":"LTO-000-001"}
```

Papel del dispositivo:

```json
{"v":1,"event":"config","role":"node"}
```

Broker con usuario y contraseña:

```json
{"v":1,"event":"config","mqttBroker":"kope.cl","mqttPort":1883,"mqttUser":"usuario","mqttPassword":"clave"}
```

Configuración completa:

```json
{
  "v": 1,
  "event": "config",
  "deviceId": "LTO-000-001",
  "role": "node",
  "wifiSsid": "mi-red",
  "wifiPassword": "...",
  "mqttBroker": "broker.hivemq.com",
  "mqttPort": 1883,
  "mqttUser": "",
  "mqttPassword": "",
  "clientId": "esp32c3-lto-000",
  "sleepMin": 30,
  "timeUrl": "https://api.kope.cl/api/getDateTime"
}
```

`sleepMin` vale para el sueño que empieza en ese mismo despertar, después del status y del data. WiFi, broker, usuario, contraseña, `clientId` y `deviceId` quedan guardados y se usan en el despertar siguiente. `role` acepta solo `node` o `gateway`. Los tópicos no se envían en el config: salen del prefijo más el `deviceId`.

Si el WiFi o el broker guardados no conectan, ese despertar reintenta una vez con los valores de `config.h`. El status de ese ciclo muestra la configuración guardada, aunque la publicación haya salido por el broker de fábrica.

## Reset

Borra el espacio `clima` de la memoria permanente. El próximo despertar usa los valores de `config.h`. Otros campos del mismo mensaje se ignoran.

```json
{"v":1,"event":"reset"}
```

Se publica retenido en el tópico `config` que la placa escucha en ese momento. Si el `deviceId` de fábrica es otro, el despertar siguiente se suscribe al tópico nuevo y este mensaje retenido queda en el tópico anterior.

## Diccionario de datos

### Comunes

| Campo | Tipo | Dónde | Regla |
| --- | --- | --- | --- |
| `v` | número | Todos | Versión del contrato. Tiene que ser `1`. |
| `deviceId` | texto | Status, data y config | Identificador del dispositivo y nivel del tópico. Hasta 39 caracteres. Vacío, espacio, `/`, `+` o `#` se rechazan. |
| `event` | texto | Todos | `wake` en el status, `data` en la medición, `config` o `reset` en la configuración. |
| `datetime` | texto o `null` | Status y data | Hora de `https://api.kope.cl/api/getDateTime`, con el formato `AAAA-MM-DD hh:mm:ss`. Sin respuesta, el valor es `null` y el campo se publica igual. |

### Status

| Campo | Tipo | Regla |
| --- | --- | --- |
| `mac` | texto | MAC del ESP32, 12 hexadecimales en minúsculas. |
| `cause` | texto | `timer` o `powerOn`. |
| `sleepMin` | número | Minutos que va a dormir en este ciclo. |
| `battery` | número | Porcentaje de carga, de `0.0` a `100.0`, un decimal. Mientras no haya medición, va en `0.0`. |
| `config` | objeto | Solo si el config pidió `report=full`. Copia de la configuración vigente. No incluye las contraseñas. |

### Objeto `config` dentro del status

| Campo | Tipo | Regla |
| --- | --- | --- |
| `deviceId` | texto | El mismo identificador del status. |
| `role` | texto | Papel del dispositivo: `node` o `gateway`. |
| `wifiSsid` | texto | Nombre de la red WiFi guardada. |
| `wifiPasswordSet` | booleano | `true` si hay contraseña WiFi guardada. La clave no viaja. |
| `mqttBroker` | texto | Host del broker guardado. |
| `mqttPort` | número | Puerto del broker. |
| `mqttUser` | texto | Usuario del broker. Vacío si el broker no lo pide. |
| `mqttPasswordSet` | booleano | `true` si hay contraseña de broker guardada. La clave no viaja. |
| `topicData` | texto | Tópico donde salen las mediciones. |
| `topicStatus` | texto | Tópico donde sale este status. |
| `clientId` | texto | Prefijo del cliente MQTT. |
| `sleepMin` | número | Minutos guardados para el sueño. |
| `timeUrl` | texto | Dirección del servicio de hora. |

### Data

| Campo | Tipo | Regla |
| --- | --- | --- |
| `sensors` | arreglo | Lista de sensores leídos en este despertar. |

### Objeto de cada sensor

| Campo | Tipo | Regla |
| --- | --- | --- |
| `type` | texto | Capacidad lógica. Para temperatura+humedad: `temp-humidity-sensor` (DHT11, DHT22, etc.). |
| `sensorModel` | texto | Modelo del sensor, por ejemplo `DHT22` o `DHT11`. |
| `role` | texto | Papel del sensor en el nodo: `ambient`, `indoor`, `outdoor`. No es el `role` del dispositivo. |
| `data` | objeto | Mediciones de ese sensor. |
| `data.temp` | número | Temperatura en grados Celsius, un decimal. |
| `data.humi` | número | Humedad relativa en porcentaje, un decimal. |

### Configuración entrante

| Campo | Tipo | Obligatorio | Se aplica | Regla |
| --- | --- | --- | --- | --- |
| `v` | número | Sí | Al validar | Solo `1`. |
| `event` | texto | Sí | Al validar | `config` actualiza. `reset` borra la memoria. |
| `deviceId` | texto | No | Próximo despertar | Mismas reglas que en el status. |
| `role` | texto | No | Al guardar | `node` o `gateway`. Otro valor se ignora y el resto se guarda. |
| `wifiSsid` | texto | No | Próximo despertar | Hasta 32 caracteres. |
| `wifiPassword` | texto | No | Próximo despertar | Hasta 64 caracteres. Mandarla es la única forma de cambiarla. |
| `mqttBroker` | texto | No | Próximo despertar | Hasta 63 caracteres. |
| `mqttPort` | número | No | Próximo despertar | De 1 a 65535. Fuera de rango se ignora. |
| `mqttUser` | texto | No | Próximo despertar | Hasta 63 caracteres. Vacío entra al broker sin usuario. |
| `mqttPassword` | texto | No | Próximo despertar | Hasta 64 caracteres. Vacía entra sin contraseña. |
| `clientId` | texto | No | Próximo despertar | Prefijo, hasta 31 caracteres. |
| `sleepMin` | número | No | Este despertar | De 1 a 10080 minutos. Fuera de rango se ignora. |
| `timeUrl` | texto | No | Próxima consulta de hora | Hasta 95 caracteres. |
| `report` | texto | No | Este despertar | `full` pide un status con objeto `config` (una vez por payload retained). `short` cancela el pedido pendiente. |

La memoria permanente guarda estas claves en el espacio `clima`: `v`, `devId`, `ssid`, `pass`, `host`, `port`, `mqttUser`, `mqttPass`, `client`, `timeUrl`, `role`, `sleep`, `rptFull` y `rptHash`. Grabar el programa no las borra. `reset` sí las borra.
