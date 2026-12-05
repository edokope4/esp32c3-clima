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

// Papel del DHT22 en el nodo (indoor, outdoor, ambient).
#define SENSOR_ROLE "ambient"

// Minutos en deep sleep. Al despertar conecta, publica y vuelve a dormir.
#define SLEEP_TIME_MIN 10

// Hora oficial consultada al conectar el WiFi y antes de la notificación de clima.
#define TIME_API_URL "https://api.kope.cl/api/getDateTime"

#endif
