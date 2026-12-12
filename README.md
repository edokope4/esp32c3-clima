# ESP32-C3 clima

Firmware para un ESP32-C3 con **dos DHT22** y un **BMP180** (presión barométrica, opcional). Al despertar conecta el WiFi, publica por MQTT un JSON de despertar y después un JSON de medición con todos los sensores que respondan. Los dos mensajes salen con QoS 2 y el firmware espera la confirmación del broker antes de seguir. Después entra en deep sleep.

## Conexiones

Dos DHT22 en la misma placa ESP32-C3 (SuperMini / DevKit). En la serigrafía del módulo el pin se llama por el número de GPIO (`4`, `5`).

| Sensor | GPIO | Nombre en la placa | Rol por defecto |
| --- | --- | --- | --- |
| DHT1 | **GPIO 4** | `4` | `ambient` (`SENSOR_ROLE_1`) |
| DHT2 | **GPIO 5** | `5` | `outdoor` (`SENSOR_ROLE_2`) |

GPIO 5 está libre junto al 4; no lo usan USB ni el flash interno en el ESP32-C3 típico.

```
        ESP32-C3                         DHT1 (ambient)      DHT2 (outdoor)
   +------------------+                 +--------------+    +--------------+
   |  3V3         GND |----+------------| 1 VCC    GND |----| 1 VCC    GND |
   |                  |    |            | 2 DAT        |    | 2 DAT        |
   |  GPIO 4  ("4")   |----)----[4,7k]--|              |    |              |
   |  GPIO 5  ("5")   |----)-----------)----[4,7k]----|              |
   +------------------+    |            +--------------+    +--------------+
                           +---- 3V3 (pull-ups DAT)
```

La resistencia de 4,7 kΩ va entre DAT y 3V3 en cada sensor. Muchos módulos DHT22 ya la traen; en ese caso no se agrega otra. El pin 3 (NC) de cada DHT22 queda libre.

| ESP32-C3 | Sensor | Uso |
| --- | --- | --- |
| 3V3 | Ambos, pin 1 VCC | Alimentación |
| GPIO 4 (`4`) | DHT1, pin 2 DAT | Datos ambient |
| GPIO 5 (`5`) | DHT2, pin 2 DAT | Datos outdoor |
| GND | Ambos, pin 4 GND | Tierra común |

### BMP180 (presión, I2C)

El BMP180 es I2C (dirección fija `0x77`) y se alimenta con **3,3 V** (no usar 5 V). Comparte masa con los DHT22 y usa dos pines libres:

| ESP32-C3 | BMP180 (módulo GY-68) | Uso |
| --- | --- | --- |
| 3V3 | VIN / VCC | Alimentación |
| GND | GND | Tierra común |
| GPIO 6 (`6`) | SDA | Datos I2C (`BMP_SDA_PIN`) |
| GPIO 7 (`7`) | SCL | Reloj I2C (`BMP_SCL_PIN`) |

- No se usan GPIO 8 y 9 (los pines por defecto de I2C en el C3) porque son pines de arranque (strapping) y el 8 suele tener el LED de la placa.
- Los módulos GY-68 traen resistencias pull-up de 4,7 kΩ en SDA y SCL. Si el tuyo no las tiene, agrega una de 4,7 kΩ de cada línea a 3V3. Cables cortos (menos de 20 cm).
- En deep sleep el BMP180 consume unos 5 µA, así que puede quedar alimentado siempre.
- Requiere las librerías **Adafruit BMP085 Library** (sirve para BMP180) y **Adafruit BusIO** (se instala como dependencia).
- Si no está conectado, el firmware lo omite y sigue publicando los DHT22. Para desactivarlo del todo: `#define BMP180_ENABLED 0`.

Aporta un sensor `pressure-sensor` con `data.pressure` en hPa (presión de la estación), `data.seaLevel` (hPa a nivel del mar, si `STATION_ALTITUDE_M` está definido), `data.altitude` (m, altitud de presión aproximada) y `data.temp` (informativa). Un barómetro no puede medir la altitud real por sí solo: la presión a nivel del mar sale de la altitud configurada, y la altitud publicada usa la atmósfera estándar:

```json
{"type":"pressure-sensor","sensorModel":"BMP180","role":"ambient","data":{"pressure":1013.2,"seaLevel":1016.9,"altitude":30,"temp":22.4}}
```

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
| `SENSOR_ROLE_1` | Papel del DHT1 (GPIO 4): `ambient`, `indoor` u `outdoor`. |
| `SENSOR_ROLE_2` | Papel del DHT2 (GPIO 5): `ambient`, `indoor` u `outdoor`. |
| `BMP180_ENABLED` | `1` (por defecto) lee el BMP180; `0` lo desactiva. |
| `BMP_SDA_PIN` / `BMP_SCL_PIN` | Pines I2C del BMP180. Por defecto GPIO 6 y GPIO 7. |
| `BMP_ROLE` | Papel del BMP180 en el nodo (por defecto `ambient`). |
| `STATION_ALTITUDE_M` | Altitud real del nodo en metros sobre el nivel del mar. Con ella el ESP32 calcula `seaLevel` (presión a nivel del mar). Si se comenta, no se publica. |
| `BMP_PUBLISH_ALTITUDE` | `1` (por defecto) publica `altitude`: altitud de presión con atmósfera estándar, aproximada (cambia con el clima). |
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
