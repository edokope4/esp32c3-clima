#include "config.h"
#include "DHT.h"
#include <ctype.h>
#include <string.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoMqttClient.h>
#include <Preferences.h>
#include <esp_sleep.h>

// Requiere la librería ArduinoMqttClient (IDE de Arduino: ArduinoMqttClient, de Arduino).

#define DHTPIN 4       // GPIO del ESP32-C3 conectado al pin DAT del DHT22
#define DHTTYPE DHT22  // Definimos que el sensor es un DHT22

// Tope de cada espera MQTT: la conexión al broker y, en QoS 2, PUBREC y PUBCOMP.
const unsigned long MQTT_TIMEOUT_MS = 10000;
const unsigned long CONFIG_WAIT_MS = 3000;
const size_t MQTT_PAYLOAD_BYTES = 768;

struct DeviceConfig {
  char deviceId[40];
  char wifiSsid[33];
  char wifiPassword[65];
  char mqttBroker[64];
  char mqttUser[64];
  char mqttPassword[65];
  char clientId[32];
  char timeUrl[96];
  char role[16];
  uint16_t mqttPort;
  uint16_t sleepMin;
};

DHT dht(DHTPIN, DHTTYPE);
WiFiClient wifiClient;
MqttClient mqtt(wifiClient);
Preferences prefs;
DeviceConfig cfg;
DeviceConfig session;
char fechaHoraArranque[32] = "";
char configTopic[96] = "";
char configBuf[MQTT_PAYLOAD_BYTES] = "";
char lastConfigPayload[MQTT_PAYLOAD_BYTES] = "";
bool configPending = false;
// Si es true, el próximo status incluye el objeto config completo (una sola vez).
bool reportFullOnce = false;
// Hash del último config que ya disparó report=full (evita rearmarlo por MQTT retain).
uint32_t reportFullConsumedHash = 0;

struct JsonBuf {
  char* data;
  size_t cap;
  size_t len;
  bool overflow;
};

bool publishStatus();

void copyStr(char* dst, size_t dstLen, const char* src) {
  if (dstLen == 0) {
    return;
  }
  if (src == nullptr) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, dstLen - 1);
  dst[dstLen - 1] = '\0';
}

void loadFactory() {
  copyStr(cfg.deviceId, sizeof(cfg.deviceId), ID_DISPOSITIVO);
  copyStr(cfg.wifiSsid, sizeof(cfg.wifiSsid), WIFI_SSID);
  copyStr(cfg.wifiPassword, sizeof(cfg.wifiPassword), WIFI_PASSWORD);
  copyStr(cfg.mqttBroker, sizeof(cfg.mqttBroker), MQTT_BROKER);
  copyStr(cfg.mqttUser, sizeof(cfg.mqttUser), MQTT_USER);
  copyStr(cfg.mqttPassword, sizeof(cfg.mqttPassword), MQTT_PASSWORD);
  copyStr(cfg.clientId, sizeof(cfg.clientId), MQTT_CLIENT_ID);
  copyStr(cfg.timeUrl, sizeof(cfg.timeUrl), TIME_API_URL);
  copyStr(cfg.role, sizeof(cfg.role), DEVICE_ROLE);
  cfg.mqttPort = MQTT_PORT;
  cfg.sleepMin = SLEEP_TIME_MIN;
}

void loadStoredString(const char* key, char* dst, size_t dstLen) {
  if (!prefs.isKey(key)) {
    return;
  }
  String value = prefs.getString(key, "");
  copyStr(dst, dstLen, value.c_str());
}

void loadConfig() {
  loadFactory();
  if (!prefs.begin("clima", true)) {
    Serial.println(F("No se pudo abrir la configuración guardada."));
    return;
  }
  if (prefs.getUChar("v", 0) == 1) {
    loadStoredString("devId", cfg.deviceId, sizeof(cfg.deviceId));
    loadStoredString("ssid", cfg.wifiSsid, sizeof(cfg.wifiSsid));
    loadStoredString("pass", cfg.wifiPassword, sizeof(cfg.wifiPassword));
    loadStoredString("host", cfg.mqttBroker, sizeof(cfg.mqttBroker));
    loadStoredString("mqttUser", cfg.mqttUser, sizeof(cfg.mqttUser));
    loadStoredString("mqttPass", cfg.mqttPassword, sizeof(cfg.mqttPassword));
    loadStoredString("client", cfg.clientId, sizeof(cfg.clientId));
    loadStoredString("timeUrl", cfg.timeUrl, sizeof(cfg.timeUrl));
    loadStoredString("role", cfg.role, sizeof(cfg.role));
    if (prefs.isKey("port")) {
      cfg.mqttPort = prefs.getUShort("port", cfg.mqttPort);
    }
    if (prefs.isKey("sleep")) {
      cfg.sleepMin = prefs.getUShort("sleep", cfg.sleepMin);
    }
    reportFullOnce = prefs.getBool("rptFull", false);
    reportFullConsumedHash = prefs.getUInt("rptHash", 0);
  }
  prefs.end();
  if (cfg.sleepMin == 0) {
    cfg.sleepMin = 1;
  }
}

uint32_t hashPayload(const char* text) {
  // FNV-1a 32-bit: basta para deduplicar el retained de report=full.
  uint32_t hash = 2166136261u;
  if (text == nullptr) {
    return hash;
  }
  for (const unsigned char* p = (const unsigned char*)text; *p != '\0'; p++) {
    hash ^= *p;
    hash *= 16777619u;
  }
  return hash;
}

void saveReportFullFlag() {
  if (!prefs.begin("clima", false)) {
    Serial.println(F("No se pudo guardar report full."));
    return;
  }
  prefs.putBool("rptFull", reportFullOnce);
  prefs.putUInt("rptHash", reportFullConsumedHash);
  prefs.end();
}

void saveConfig() {
  if (!prefs.begin("clima", false)) {
    Serial.println(F("No se pudo guardar la configuración."));
    return;
  }
  prefs.putUChar("v", 1);
  prefs.putString("devId", cfg.deviceId);
  prefs.putString("ssid", cfg.wifiSsid);
  prefs.putString("pass", cfg.wifiPassword);
  prefs.putString("host", cfg.mqttBroker);
  prefs.putString("mqttUser", cfg.mqttUser);
  prefs.putString("mqttPass", cfg.mqttPassword);
  prefs.putString("client", cfg.clientId);
  prefs.putString("timeUrl", cfg.timeUrl);
  prefs.putString("role", cfg.role);
  prefs.putUShort("port", cfg.mqttPort);
  prefs.putUShort("sleep", cfg.sleepMin);
  prefs.putBool("rptFull", reportFullOnce);
  prefs.putUInt("rptHash", reportFullConsumedHash);
  prefs.end();
}

void topicFor(char* out, size_t outLen, const char* kind) {
  snprintf(out, outLen, "%s/%s/%s", MQTT_TOPIC_PREFIX, cfg.deviceId, kind);
}

void formatMac(char* out, size_t outLen) {
  uint64_t mac = ESP.getEfuseMac();
  snprintf(out, outLen, "%02x%02x%02x%02x%02x%02x",
           (unsigned)(mac & 0xFF),
           (unsigned)((mac >> 8) & 0xFF),
           (unsigned)((mac >> 16) & 0xFF),
           (unsigned)((mac >> 24) & 0xFF),
           (unsigned)((mac >> 32) & 0xFF),
           (unsigned)((mac >> 40) & 0xFF));
}

const char* causaDespertar() {
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
    return "timer";
  }
  return "powerOn";
}

void datetimeJson(const char* value, char* out, size_t outLen) {
  if (value != nullptr && value[0] != '\0') {
    snprintf(out, outLen, "\"%s\"", value);
  } else {
    snprintf(out, outLen, "null");
  }
}

bool extractJsonString(const String& body, const char* key, char* out, size_t outLen) {
  String token = String("\"") + key + "\"";
  int pos = body.indexOf(token);
  if (pos < 0) {
    return false;
  }

  pos = body.indexOf(':', pos + token.length());
  if (pos < 0) {
    return false;
  }
  pos++;

  while (pos < (int)body.length() && isspace((unsigned char)body[pos])) {
    pos++;
  }
  if (pos >= (int)body.length() || body[pos] != '"') {
    return false;
  }
  pos++;

  size_t n = 0;
  while (pos < (int)body.length()) {
    char c = body[pos++];
    if (c == '\\' && pos < (int)body.length()) {
      char escaped = body[pos++];
      if (escaped == 'n') {
        c = '\n';
      } else if (escaped == 'r') {
        c = '\r';
      } else if (escaped == 't') {
        c = '\t';
      } else {
        c = escaped;
      }
    } else if (c == '"') {
      if (n >= outLen) {
        return false;
      }
      out[n] = '\0';
      return true;
    }
    if (n + 1 >= outLen) {
      return false;
    }
    out[n++] = c;
  }
  return false;
}

bool extractQuoted(const String& body, const char* key, char* out, size_t outLen) {
  return extractJsonString(body, key, out, outLen);
}

bool extractNumber(const String& body, const char* key, long* out) {
  String token = String("\"") + key + "\"";
  int pos = body.indexOf(token);
  if (pos < 0) {
    return false;
  }

  pos = body.indexOf(':', pos + token.length());
  if (pos < 0) {
    return false;
  }
  pos++;

  while (pos < (int)body.length() && isspace((unsigned char)body[pos])) {
    pos++;
  }
  if (pos >= (int)body.length() || !isdigit((unsigned char)body[pos])) {
    return false;
  }

  long value = 0;
  while (pos < (int)body.length() && isdigit((unsigned char)body[pos])) {
    value = value * 10 + (body[pos] - '0');
    if (value > 65535) {
      return false;
    }
    pos++;
  }
  *out = value;
  return true;
}

bool fetchDateTime(char* datetime, size_t datetimeLen) {
  if (WiFi.status() != WL_CONNECTED || cfg.timeUrl[0] == '\0') {
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(10000);
  if (!http.begin(client, cfg.timeUrl)) {
    Serial.println(F("No se pudo iniciar la consulta de hora."));
    return false;
  }

  Serial.println(F("Consultando hora en api.kope.cl..."));
  int status = http.GET();
  if (status != HTTP_CODE_OK) {
    Serial.print(F("getDateTime respondió: "));
    Serial.println(status);
    http.end();
    return false;
  }

  String body = http.getString();
  http.end();

  char date[16];
  char timeText[16];
  if (!extractQuoted(body, "date", date, sizeof(date)) ||
      !extractQuoted(body, "time", timeText, sizeof(timeText))) {
    Serial.println(F("getDateTime no trajo date y time."));
    return false;
  }

  snprintf(datetime, datetimeLen, "%s %s", date, timeText);
  if (mqtt.connected()) {
    mqtt.poll();
  }
  return true;
}

bool tryWiFi(const char* ssid, const char* password) {
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print('.');
    attempts++;
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }

  copyStr(session.wifiSsid, sizeof(session.wifiSsid), ssid);
  copyStr(session.wifiPassword, sizeof(session.wifiPassword), password);
  return true;
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  Serial.print(F("Conectando a WiFi "));
  Serial.println(cfg.wifiSsid);
  bool connected = tryWiFi(cfg.wifiSsid, cfg.wifiPassword);
  if (!connected &&
      (strcmp(cfg.wifiSsid, WIFI_SSID) != 0 || strcmp(cfg.wifiPassword, WIFI_PASSWORD) != 0)) {
    Serial.println(F("WiFi guardado falló. Reintento con la configuración de fábrica."));
    connected = tryWiFi(WIFI_SSID, WIFI_PASSWORD);
  }
  if (!connected) {
    Serial.println(F("No se pudo conectar al WiFi."));
    return;
  }

  Serial.print(F("WiFi conectado. IP: "));
  Serial.println(WiFi.localIP());

  if (fetchDateTime(fechaHoraArranque, sizeof(fechaHoraArranque))) {
    Serial.print(F("Hora al conectar: "));
    Serial.println(fechaHoraArranque);
  } else {
    fechaHoraArranque[0] = '\0';
    Serial.println(F("No se pudo obtener la hora al conectar el WiFi."));
  }
}

bool tryMqtt(const char* broker, uint16_t port, const char* clientPrefix, const char* username, const char* password) {
  if (mqtt.connected()) {
    mqtt.stop();
  }

  char clientId[48];
  snprintf(clientId, sizeof(clientId), "%s-%04X", clientPrefix,
           (unsigned)(ESP.getEfuseMac() & 0xFFFF));
  mqtt.setId(clientId);
  mqtt.setUsernamePassword(username != nullptr ? username : "", password != nullptr ? password : "");

  Serial.print(F("Conectando a MQTT "));
  Serial.println(broker);
  if (!mqtt.connect(broker, port)) {
    Serial.print(F("Fallo MQTT, código: "));
    Serial.println(mqtt.connectError());
    return false;
  }

  copyStr(session.mqttBroker, sizeof(session.mqttBroker), broker);
  session.mqttPort = port;
  copyStr(session.mqttUser, sizeof(session.mqttUser), username);
  copyStr(session.mqttPassword, sizeof(session.mqttPassword), password);
  copyStr(session.clientId, sizeof(session.clientId), clientPrefix);
  char statusTopic[96];
  char dataTopic[96];
  topicFor(statusTopic, sizeof(statusTopic), "status");
  topicFor(dataTopic, sizeof(dataTopic), "data");
  Serial.print(F("MQTT conectado. Status: "));
  Serial.println(statusTopic);
  Serial.print(F("Data: "));
  Serial.println(dataTopic);
  return true;
}

void connectMqtt() {
  if (mqtt.connected() || WiFi.status() != WL_CONNECTED) {
    return;
  }

  if (tryMqtt(cfg.mqttBroker, cfg.mqttPort, cfg.clientId, cfg.mqttUser, cfg.mqttPassword)) {
    return;
  }
  if (strcmp(cfg.mqttBroker, MQTT_BROKER) != 0 || cfg.mqttPort != MQTT_PORT ||
      strcmp(cfg.mqttUser, MQTT_USER) != 0 || strcmp(cfg.mqttPassword, MQTT_PASSWORD) != 0) {
    Serial.println(F("Broker guardado falló. Reintento con la configuración de fábrica."));
    tryMqtt(MQTT_BROKER, MQTT_PORT, MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD);
  }
}

void onMqttMessage(int messageSize) {
  String topic = mqtt.messageTopic();
  if (topic != configTopic || messageSize <= 0 || messageSize >= (int)sizeof(configBuf)) {
    while (mqtt.available()) {
      mqtt.read();
    }
    if (topic == configTopic) {
      Serial.println(F("Configuración descartada: mensaje vacío o demasiado largo."));
    }
    return;
  }

  int n = 0;
  while (n < messageSize && mqtt.available()) {
    configBuf[n++] = (char)mqtt.read();
  }
  configBuf[n] = '\0';
  configPending = true;
}

void subscribeConfig() {
  if (!mqtt.connected()) {
    return;
  }

  topicFor(configTopic, sizeof(configTopic), "config");
  Serial.print(F("Suscrito a configuración: "));
  Serial.println(configTopic);
  mqtt.subscribe(configTopic, 2);
}

bool eraseStoredConfig() {
  if (!prefs.begin("clima", false)) {
    Serial.println(F("No se pudo borrar la configuración guardada."));
    return false;
  }
  bool cleared = prefs.clear();
  prefs.end();
  if (!cleared) {
    Serial.println(F("No se pudo borrar la configuración guardada."));
    return false;
  }

  bool linkChanged = strcmp(cfg.wifiSsid, WIFI_SSID) != 0 ||
                     strcmp(cfg.wifiPassword, WIFI_PASSWORD) != 0 ||
                     strcmp(cfg.mqttBroker, MQTT_BROKER) != 0 ||
                     cfg.mqttPort != MQTT_PORT ||
                     strcmp(cfg.mqttUser, MQTT_USER) != 0 ||
                     strcmp(cfg.mqttPassword, MQTT_PASSWORD) != 0 ||
                     strcmp(cfg.clientId, MQTT_CLIENT_ID) != 0 ||
                     strcmp(cfg.deviceId, ID_DISPOSITIVO) != 0;
  loadFactory();
  Serial.println(F("Configuración borrada. El próximo despertar usa los valores de fábrica."));
  return linkChanged;
}

bool applyConfig(const char* json) {
  String body(json);
  long version = 0;
  char event[16];
  if (!extractNumber(body, "v", &version) || version != 1) {
    Serial.println(F("Configuración ignorada: v distinta de 1."));
    return false;
  }
  if (!extractJsonString(body, "event", event, sizeof(event)) ||
      (strcmp(event, "config") != 0 && strcmp(event, "reset") != 0)) {
    Serial.println(F("Configuración ignorada: event no es config ni reset."));
    return false;
  }
  if (strcmp(event, "reset") == 0) {
    return eraseStoredConfig();
  }

  char value[96];
  bool linkChanged = false;
  if (extractJsonString(body, "deviceId", value, sizeof(cfg.deviceId))) {
    if (strchr(value, '/') == nullptr && strchr(value, '+') == nullptr &&
        strchr(value, '#') == nullptr && strchr(value, ' ') == nullptr && value[0] != '\0') {
      copyStr(cfg.deviceId, sizeof(cfg.deviceId), value);
    } else {
      Serial.println(F("deviceId ignorado: no sirve como nivel de tópico."));
    }
  }
  if (extractJsonString(body, "wifiSsid", value, sizeof(cfg.wifiSsid))) {
    if (strcmp(value, session.wifiSsid) != 0) {
      linkChanged = true;
    }
    copyStr(cfg.wifiSsid, sizeof(cfg.wifiSsid), value);
  }
  if (extractJsonString(body, "wifiPassword", value, sizeof(cfg.wifiPassword))) {
    if (strcmp(value, session.wifiPassword) != 0) {
      linkChanged = true;
    }
    copyStr(cfg.wifiPassword, sizeof(cfg.wifiPassword), value);
  }
  if (extractJsonString(body, "mqttBroker", value, sizeof(cfg.mqttBroker))) {
    if (strcmp(value, session.mqttBroker) != 0) {
      linkChanged = true;
    }
    copyStr(cfg.mqttBroker, sizeof(cfg.mqttBroker), value);
  }
  if (extractJsonString(body, "mqttUser", value, sizeof(cfg.mqttUser))) {
    if (strcmp(value, session.mqttUser) != 0) {
      linkChanged = true;
    }
    copyStr(cfg.mqttUser, sizeof(cfg.mqttUser), value);
  }
  if (extractJsonString(body, "mqttPassword", value, sizeof(cfg.mqttPassword))) {
    if (strcmp(value, session.mqttPassword) != 0) {
      linkChanged = true;
    }
    copyStr(cfg.mqttPassword, sizeof(cfg.mqttPassword), value);
  }
  if (extractJsonString(body, "clientId", value, sizeof(cfg.clientId))) {
    if (strcmp(value, session.clientId) != 0) {
      linkChanged = true;
    }
    copyStr(cfg.clientId, sizeof(cfg.clientId), value);
  }
  if (extractJsonString(body, "timeUrl", value, sizeof(cfg.timeUrl))) {
    copyStr(cfg.timeUrl, sizeof(cfg.timeUrl), value);
  }
  if (extractJsonString(body, "role", value, sizeof(value))) {
    if (strcmp(value, "node") == 0 || strcmp(value, "gateway") == 0) {
      copyStr(cfg.role, sizeof(cfg.role), value);
    } else {
      Serial.println(F("role ignorado: solo node o gateway."));
    }
  }

  long number = 0;
  if (extractNumber(body, "mqttPort", &number) && number >= 1 && number <= 65535) {
    if ((uint16_t)number != session.mqttPort) {
      linkChanged = true;
    }
    cfg.mqttPort = (uint16_t)number;
  }
  if (extractNumber(body, "sleepMin", &number) && number >= 1 && number <= 10080) {
    cfg.sleepMin = (uint16_t)number;
  }
  if (extractJsonString(body, "report", value, sizeof(value))) {
    if (strcmp(value, "full") == 0) {
      uint32_t cfgHash = hashPayload(json);
      if (cfgHash != reportFullConsumedHash) {
        reportFullOnce = true;
        Serial.println(F("Status completo solicitado (report=full)."));
      } else {
        Serial.println(F("report=full ya consumido para este config retained."));
      }
    } else if (strcmp(value, "short") == 0) {
      reportFullOnce = false;
      reportFullConsumedHash = 0;
    } else {
      Serial.println(F("report ignorado: use full o short."));
    }
  }

  saveConfig();
  Serial.println(F("Configuración guardada."));
  return linkChanged;
}

void serviceConfig() {
  if (!configPending) {
    return;
  }
  configPending = false;
  if (strcmp(configBuf, lastConfigPayload) == 0) {
    return;
  }
  copyStr(lastConfigPayload, sizeof(lastConfigPayload), configBuf);
  if (applyConfig(configBuf)) {
    Serial.println(F("La conexión nueva se usa en el próximo despertar."));
  }
  // Tras aplicar config, si pidieron status completo, republicar en este mismo ciclo.
  if (reportFullOnce) {
    publishStatus();
  }
}

void waitForConfig() {
  unsigned long start = millis();
  while (millis() - start < CONFIG_WAIT_MS) {
    if (mqtt.connected()) {
      mqtt.poll();
    }
    serviceConfig();
    delay(20);
  }
}

void jbInit(JsonBuf& buf, char* data, size_t cap) {
  buf.data = data;
  buf.cap = cap;
  buf.len = 0;
  buf.overflow = cap == 0;
  if (cap > 0) {
    data[0] = '\0';
  }
}

void jbAdd(JsonBuf& buf, const char* text) {
  if (buf.overflow || text == nullptr) {
    return;
  }
  size_t textLen = strlen(text);
  if (buf.len + textLen + 1 > buf.cap) {
    buf.overflow = true;
    return;
  }
  memcpy(buf.data + buf.len, text, textLen);
  buf.len += textLen;
  buf.data[buf.len] = '\0';
}

void jbChar(JsonBuf& buf, char c) {
  char text[2] = {c, '\0'};
  jbAdd(buf, text);
}

void jbQuoted(JsonBuf& buf, const char* text) {
  jbChar(buf, '"');
  if (text == nullptr) {
    text = "";
  }
  for (const unsigned char* p = (const unsigned char*)text; *p != '\0'; p++) {
    if (*p == '"' || *p == '\\') {
      jbChar(buf, '\\');
      jbChar(buf, (char)*p);
    } else if (*p < 0x20) {
      char escaped[8];
      snprintf(escaped, sizeof(escaped), "\\u%04x", *p);
      jbAdd(buf, escaped);
    } else {
      jbChar(buf, (char)*p);
    }
  }
  jbChar(buf, '"');
}

bool publishMqtt(const char* topic, const char* payload) {
  if (!mqtt.beginMessage(topic, false, (uint8_t)2)) {
    return false;
  }
  mqtt.print(payload);
  return mqtt.endMessage();
}

bool publishStatus() {
  if (!mqtt.connected()) {
    Serial.println(F("MQTT desconectado: no se envió el status."));
    return false;
  }

  const bool includeConfig = reportFullOnce;
  char datetime[40];
  datetimeJson(fechaHoraArranque, datetime, sizeof(datetime));
  char mac[13];
  formatMac(mac, sizeof(mac));
  char statusTopic[96];
  char dataTopic[96];
  topicFor(statusTopic, sizeof(statusTopic), "status");
  topicFor(dataTopic, sizeof(dataTopic), "data");

  char payload[MQTT_PAYLOAD_BYTES];
  JsonBuf json;
  jbInit(json, payload, sizeof(payload));
  jbAdd(json, "{\"v\":1,\"deviceId\":");
  jbQuoted(json, cfg.deviceId);
  jbAdd(json, ",\"mac\":");
  jbQuoted(json, mac);
  jbAdd(json, ",\"event\":\"wake\",\"cause\":");
  jbQuoted(json, causaDespertar());
  jbAdd(json, ",\"datetime\":");
  jbAdd(json, datetime);
  jbAdd(json, ",\"sleepMin\":");
  char number[8];
  snprintf(number, sizeof(number), "%u", (unsigned)cfg.sleepMin);
  jbAdd(json, number);
  // Hasta tener medición real, la carga va en 0.0 (porcentaje, un decimal).
  jbAdd(json, ",\"battery\":0.0");

  if (includeConfig) {
    jbAdd(json, ",\"config\":{\"deviceId\":");
    jbQuoted(json, cfg.deviceId);
    jbAdd(json, ",\"role\":");
    jbQuoted(json, cfg.role);
    jbAdd(json, ",\"wifiSsid\":");
    jbQuoted(json, cfg.wifiSsid);
    jbAdd(json, ",\"wifiPasswordSet\":");
    jbAdd(json, cfg.wifiPassword[0] != '\0' ? "true" : "false");
    jbAdd(json, ",\"mqttBroker\":");
    jbQuoted(json, cfg.mqttBroker);
    jbAdd(json, ",\"mqttPort\":");
    snprintf(number, sizeof(number), "%u", (unsigned)cfg.mqttPort);
    jbAdd(json, number);
    jbAdd(json, ",\"mqttUser\":");
    jbQuoted(json, cfg.mqttUser);
    jbAdd(json, ",\"mqttPasswordSet\":");
    jbAdd(json, cfg.mqttPassword[0] != '\0' ? "true" : "false");
    jbAdd(json, ",\"topicData\":");
    jbQuoted(json, dataTopic);
    jbAdd(json, ",\"topicStatus\":");
    jbQuoted(json, statusTopic);
    jbAdd(json, ",\"clientId\":");
    jbQuoted(json, cfg.clientId);
    jbAdd(json, ",\"sleepMin\":");
    snprintf(number, sizeof(number), "%u", (unsigned)cfg.sleepMin);
    jbAdd(json, number);
    jbAdd(json, ",\"timeUrl\":");
    jbQuoted(json, cfg.timeUrl);
    jbAdd(json, "}");
  }
  jbAdd(json, "}");

  if (json.overflow) {
    Serial.println(F("No se publica el status: el JSON no cabe en el búfer."));
    return false;
  }

  if (!publishMqtt(statusTopic, payload)) {
    Serial.println(F("No se pudo publicar el status (QoS 2)."));
    return false;
  }

  if (includeConfig) {
    reportFullOnce = false;
    if (lastConfigPayload[0] != '\0') {
      reportFullConsumedHash = hashPayload(lastConfigPayload);
    } else if (configBuf[0] != '\0') {
      reportFullConsumedHash = hashPayload(configBuf);
    }
    saveReportFullFlag();
    Serial.println(F("Status completo publicado (report=full consumido)."));
  }

  Serial.print(F("Status publicado: "));
  Serial.println(payload);
  return true;
}

bool publishData() {
  float humedad = dht.readHumidity();
  float temperatura = dht.readTemperature();

  if (isnan(humedad) || isnan(temperatura)) {
    Serial.println(F("¡Error! No se pudo leer el sensor DHT22. Revisa las conexiones."));
    return false;
  }

  Serial.print(F("Humedad: "));
  Serial.print(humedad, 1);
  Serial.print(F("%  |  Temperatura: "));
  Serial.print(temperatura, 1);
  Serial.println(F("°C"));

  if (!mqtt.connected()) {
    Serial.println(F("MQTT desconectado: la medición quedó solo en el monitor serial."));
    return false;
  }

  char fechaHora[32] = "";
  if (!fetchDateTime(fechaHora, sizeof(fechaHora))) {
    fechaHora[0] = '\0';
    Serial.println(F("Sin hora de KOPE: datetime queda null."));
  }
  if (!mqtt.connected()) {
    Serial.println(F("MQTT desconectado: la medición quedó solo en el monitor serial."));
    return false;
  }

  char datetime[40];
  datetimeJson(fechaHora, datetime, sizeof(datetime));

  char tempStr[16];
  char humStr[16];
  dtostrf(temperatura, 0, 1, tempStr);
  dtostrf(humedad, 0, 1, humStr);

  char payload[MQTT_PAYLOAD_BYTES];
  JsonBuf json;
  jbInit(json, payload, sizeof(payload));
  jbAdd(json, "{\"v\":1,\"deviceId\":");
  jbQuoted(json, cfg.deviceId);
  jbAdd(json, ",\"event\":\"data\",\"datetime\":");
  jbAdd(json, datetime);
  jbAdd(json, ",\"sensors\":[{\"type\":\"temp-humidity-sensor\",\"sensorModel\":\"DHT22\",\"role\":");
  jbQuoted(json, SENSOR_ROLE);
  jbAdd(json, ",\"data\":{\"temp\":");
  jbAdd(json, tempStr);
  jbAdd(json, ",\"humi\":");
  jbAdd(json, humStr);
  jbAdd(json, "}}]}");

  if (json.overflow) {
    Serial.println(F("No se publica la medición: el JSON no cabe en el búfer."));
    return false;
  }

  char dataTopic[96];
  topicFor(dataTopic, sizeof(dataTopic), "data");
  if (!publishMqtt(dataTopic, payload)) {
    Serial.println(F("No se pudo publicar data (QoS 2)."));
    return false;
  }

  Serial.print(F("Data publicado: "));
  Serial.println(payload);
  return true;
}

void enterDeepSleep() {
  Serial.print(F("Deep sleep por "));
  Serial.print(cfg.sleepMin);
  Serial.println(F(" minutos."));
  Serial.flush();

  if (mqtt.connected()) {
    mqtt.stop();
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(100);

  esp_sleep_enable_timer_wakeup((uint64_t)cfg.sleepMin * 60ULL * 1000000ULL);
  esp_deep_sleep_start();
}

void setup() {
  Serial.begin(115200);

  // Pausa fundamental para permitir que el USB nativo del ESP32-C3 se establezca
  delay(3000);

  Serial.println();
  Serial.println(F("===================================="));
  Serial.println(F(" Clima ESP32-C3: DHT22 + WiFi + MQTT"));
  Serial.println(F("===================================="));

  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
    Serial.println(F("Despertar por temporizador."));
  } else {
    Serial.println(F("Arranque."));
  }

  loadConfig();
  Serial.print(F("Un status y un data, luego deep sleep "));
  Serial.print(cfg.sleepMin);
  Serial.println(F(" min."));

  dht.begin();
  mqtt.setConnectionTimeout(MQTT_TIMEOUT_MS);
  mqtt.setTxPayloadSize(MQTT_PAYLOAD_BYTES);
  mqtt.onMessage(onMqttMessage);

  // El DHT22 necesita estabilizarse antes de la lectura de este arranque.
  delay(2000);

  connectWiFi();
  connectMqtt();
  publishStatus();
  if (!mqtt.connected()) {
    connectMqtt();
  }
  publishData();
  if (!mqtt.connected()) {
    connectMqtt();
  }
  subscribeConfig();
  waitForConfig();
  enterDeepSleep();
}

void loop() {
  // El deep sleep reinicia el chip; el ciclo vive en setup().
}
