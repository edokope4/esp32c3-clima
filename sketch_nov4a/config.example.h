#ifndef CONFIG_H
#define CONFIG_H

// Copiar este archivo a config.h y completar la red local y los tópicos.
// config.h no se sube al repositorio.

// === WiFi ===
#define WIFI_SSID "<ESSID>"
#define WIFI_PASSWORD "<PASSWORD>"

// === MQTT ===
// Broker público HiveMQ (sin usuario ni contraseña), puerto estándar sin TLS.
#define MQTT_BROKER "broker.hivemq.com"
#define MQTT_PORT 1883
// Vacíos: el broker no pide usuario. Si se completan, viajan en el CONNECT.
#define MQTT_USER ""
#define MQTT_PASSWORD ""
#define MQTT_TOPIC_PREFIX "cl/kope/iot/lto"
#define MQTT_CLIENT_ID "esp32c3-clima"

// Identificador que viaja en el campo deviceId del JSON.
#define ID_DISPOSITIVO "lto-monitor-clima"

// node publica mediciones. gateway concentra otros dispositivos.
#define DEVICE_ROLE "node"

// Papeles de cada DHT22 (indoor, outdoor, ambient).
// DHT1 = GPIO 4 (serigrafía "4"). DHT2 = GPIO 5 (serigrafía "5").
#define SENSOR_ROLE_1 "ambient"
#define SENSOR_ROLE_2 "outdoor"

// Barómetro BMP180 (I2C, 3,3 V, dirección 0x77). 0 lo desactiva.
// SDA = GPIO 6, SCL = GPIO 7 (no usar 8/9: son pines de arranque en el C3).
#define BMP180_ENABLED 1
#define BMP_SDA_PIN 6
#define BMP_SCL_PIN 7
#define BMP_ROLE "ambient"
// Altitud REAL del nodo sobre el nivel del mar, en metros. Con ella el ESP32 calcula la presión
// reducida al nivel del mar (seaLevel, hPa). Si se comenta, no se publica seaLevel.
// #define STATION_ALTITUDE_M 0.0
// 1 publica también `altitude` (m): altitud de presión con atmósfera estándar (1013,25 hPa).
// Es aproximada: cambia con el clima (~8 m por hPa).
#define BMP_PUBLISH_ALTITUDE 1

// Minutos en deep sleep. Al despertar conecta, publica y vuelve a dormir.
#define SLEEP_TIME_MIN 10

// Hora oficial consultada al conectar el WiFi y antes de la notificación de clima.
#define TIME_API_URL "https://api.kope.cl/api/getDateTime"

#endif
