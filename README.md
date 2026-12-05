# ESP32-C3 clima

Firmware para un ESP32-C3 con sensor DHT22. Al despertar conecta el WiFi, publica por MQTT un JSON de despertar y después un JSON de medición con el identificador del dispositivo, la temperatura, la humedad y la fecha-hora. Los dos mensajes salen con QoS 2 y el firmware espera la confirmación del broker antes de seguir. Después entra en deep sleep.

## Conexiones

El dato del DHT22 entra por el **GPIO 4**. La alimentación del sensor es la de 3,3 V de la placa. El pin 3 del DHT22 no se conecta.

```
        ESP32-C3                              DHT22
   +------------------+                 +------------------+
   |                  |                 |  1 VCC           |
   |  3V3         GND |-----------------|  4 GND           |
   |                  |                 |                  |
   |  GPIO 4          |------[4,7k]-----|  2 DAT           |
   |                  |         |        |  3 NC  (libre)  |
   +------------------+         |        +------------------+
                                |
                               3V3
```

La resistencia de 4,7 kΩ va entre DAT y 3V3. Muchos módulos DHT22 ya la traen en la plaqueta; en ese caso no se agrega otra.

| ESP32-C3 | DHT22 | Uso |
| --- | --- | --- |
| 3V3 | Pin 1, VCC | Alimentación |
| GPIO 4 | Pin 2, DAT | Datos |
| — | Pin 3, NC | Sin conexión |
| GND | Pin 4, GND | Tierra común |

El monitor serial usa el USB nativo de la placa, a 115200 baudios. Durante el deep sleep ese USB se desconecta y vuelve a aparecer al despertar.

## Archivo de configuración

El sketch incluye `sketch_nov4a/config.h`. Ese archivo **no está en el repositorio**: `.gitignore` lo deja solo en la máquina donde se compila.

En el repositorio está `sketch_nov4a/config.example.h`, con los mismos campos y sin la red ni la contraseña. Para usarlo:

```bash
cp sketch_nov4a/config.example.h sketch_nov4a/config.h
```

Después se edita `config.h` en local: la red, la contraseña y los tópicos MQTT. No hay que commitearlo.

El sketch usa la librería ArduinoMqttClient. En el IDE de Arduino hay que instalarla antes de compilar (ArduinoMqttClient, de Arduino).

| Campo | Qué define |
| --- | --- |
| `WIFI_SSID` | Nombre de la red WiFi. |
| `WIFI_PASSWORD` | Contraseña de esa red. |
| `MQTT_BROKER` | Servidor MQTT. El ejemplo usa `broker.hivemq.com`. |
| `MQTT_PORT` | Puerto del broker. `1883` es el puerto sin cifrado. |
| `MQTT_USER` | Usuario del broker. Vacío si el broker no lo pide. |
| `MQTT_PASSWORD` | Contraseña de ese usuario. Vacía si el broker no la pide. |
| `MQTT_TOPIC_PREFIX` | Prefijo de los tópicos: lugar incluido. El firmware agrega el `deviceId` y `status`, `data` o `config`. |
| `SENSOR_ROLE` | Papel del DHT22 en el nodo: `ambient`, `indoor` u `outdoor`. |
| `MQTT_CLIENT_ID` | Prefijo del cliente MQTT. El firmware le agrega parte del MAC para no repetir el identificador. |
| `ID_DISPOSITIVO` | ID inicial. Arma los tópicos y viaja en el campo `deviceId`. |
| `DEVICE_ROLE` | Papel de fábrica: `node` o `gateway`. |
| `SLEEP_TIME_MIN` | Minutos en deep sleep. Al despertar conecta de nuevo, envía los dos mensajes y vuelve a dormir. |
| `TIME_API_URL` | Servicio que devuelve la fecha y la hora. Se consulta al conectar el WiFi y otra vez justo antes de la notificación de clima. |

Los dos mensajes van en QoS 2 y sin retain. El status habitual es corto. La configuración completa solo viaja si el config pide `"report":"full"`:

```json
{"v":1,"deviceId":"LTO-000-001","mac":"9ccc017e19d8","event":"wake","cause":"timer","datetime":"2026-11-14 17:15:08","sleepMin":10,"battery":0.0}
```

Ese JSON sale en `cl/kope/iot/lto/LTO-000-001/status`. La medición sale en `.../data`. `cause` vale `timer` si salió del deep sleep programado, o `powerOn` si fue alimentación o reset. `sleepMin` son los minutos que va a dormir. Si no hay internet o el servicio de hora no responde, `datetime` va en `null` y el mensaje se publica igual. `battery` es el porcentaje de carga con un decimal; mientras no haya medición va en `0.0`.

Después de los dos mensajes, el módulo se suscribe a `cl/kope/iot/lto/<deviceId>/config`, revisa si hay un mensaje retenido y recién entonces se duerme. Solo se actualizan los campos presentes y se guardan en la memoria permanente. La red, el broker y un `deviceId` nuevo se usan en el despertar siguiente. `sleepMin`, si vino en el mensaje, vale para el sueño que empieza enseguida. `role` acepta `node` o `gateway`; otro valor se ignora. Con `"report":"full"` republica un status con el objeto `config` en el mismo ciclo (una sola vez por payload retained). Si el WiFi o el broker guardados no conectan, ese despertar reintenta una vez con los valores de `config.h`.

```json
{"v":1,"event":"config","report":"full"}
```

```json
{"v":1,"event":"config","deviceId":"LTO-000-001","role":"node","wifiSsid":"mi-red","wifiPassword":"...","mqttBroker":"broker.hivemq.com","mqttPort":1883,"mqttUser":"","mqttPassword":"...","clientId":"esp32c3-lto-000","sleepMin":10,"timeUrl":"https://api.kope.cl/api/getDateTime"}
```

La medición:

```json
{"v":1,"deviceId":"LTO-000-001","event":"data","datetime":"2026-11-14 17:15:08","sensors":[{"type":"temp-humidity-sensor","sensorModel":"DHT22","role":"ambient","data":{"temp":23.5,"humi":48.2}}]}
```

`datetime` sale de [api.kope.cl/api/getDateTime](https://api.kope.cl/api/getDateTime). Si no hay internet o esa consulta falla, `datetime` va en `null` y la medición se publica igual. Si no hay WiFi o el broker no responde, el módulo lo deja en el monitor serial y se duerme igual.
