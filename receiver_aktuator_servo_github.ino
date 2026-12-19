#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <time.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <ESP32Servo.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_arduino_version.h>

#define FW_TITLE   "receiver_aktuator_servo"
#define FW_VERSION "3.0.0"
#define FW_BOARD   "esp32"
#define LOG(fmt, ...) Serial.printf("[%lu] " fmt "\n", millis(), ##__VA_ARGS__)

const char* WIFI_SSID     = "ISI_SSID";
const char* WIFI_PASSWORD = "ISI_PASSWORD";
const char* MQTT_HOST     = "ISI_MQTT_HOST";
const uint16_t MQTT_PORT  = ISI_MQTT_PORT;
const char* TOPIC_PREFIX  = "ISI_TOPIC_PREFIX";
const char* ACCESS_TOKEN  = "ISI_ACCESS_TOKEN";

#define USE_TLS 1
const char* ROOT_CA = R"PEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)PEM";

#define SERVO_PIN 18
#define LED_PIN   2
const unsigned long RECOVER_MS = 15000UL;
const unsigned long SEND_INTERVAL_MS = 10000UL, STATUS_EVERY_MS = 5UL * 60 * 1000;
const long CLOCK_TOLERANCE_S = 2;

const uint8_t TRIGGER_MAC[6] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

#if USE_TLS
WiFiClientSecure network;
#else
WiFiClient network;
#endif
PubSubClient mqtt(network);
Preferences prefs;

String topicTelemetry, topicDesired, topicCommands, topicErrors, topicFirmware, topicStatus, topicRules;
Servo servo;
int clearAngle = 90;
int servoAngle = 90;
String storedRuleJson = "";
uint32_t lastRuleHash = 0;
volatile bool nvsSavePending = false;
bool lampOn = false, espNowReady = false;
unsigned long lastSend = 0, lastStatus = 0, lastRecovery = 0;

volatile bool pendingCmd = false;
volatile uint32_t pendingSeq = 0;
volatile int16_t pendingAngle = 90;
char pendingMethod[20] = {0};
uint32_t lastHandledSeq = 0;

long otaUpdateId = 0, lastOtaUpdateId = 0;
String otaUrl;
int otaLastPercent = -1;

#define ESPNOW_MAGIC 0xA55A2026
#pragma pack(push, 1)
struct EspNowPacket {
  uint32_t magic;
  uint8_t  type;
  uint32_t sequence;
  char     method[20];
  int16_t  angle;
  uint16_t frequency;
  uint16_t durationMs;
  uint8_t  success;
};
#pragma pack(pop)

bool clockIsSet() { return time(nullptr) > 1700000000; }

uint32_t computeHash(const uint8_t* data, size_t len) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++) {
    h ^= data[i];
    h *= 16777619u;
  }
  return h;
}

int parseClearAngleFromJson(const String& jsonStr) {
  if (jsonStr.length() == 0) return 90;
  JsonDocument doc;
  if (deserializeJson(doc, jsonStr)) return 90;
  JsonArrayConst actions = doc["actions"].as<JsonArrayConst>();
  for (JsonVariantConst item : actions) {
    JsonObjectConst a = item.as<JsonObjectConst>();
    if (strcmp((const char*)(a["run_on"] | ""), "CLEAR") != 0) continue;
    if (strcmp((const char*)(a["method"] | ""), "putar_servo") != 0) continue;
    int ang = a["params"]["angle"] | -1;
    if (ang >= 0 && ang <= 180) return ang;
  }
  return 90;
}

void loadClearAngleNvs() {
  prefs.begin("servocfg", true);
  storedRuleJson = prefs.getString("rule_json", "");
  lastRuleHash = prefs.getUInt("hash", 0);
  prefs.end();
  clearAngle = parseClearAngleFromJson(storedRuleJson);
  servoAngle = clearAngle;
  LOG("Servo NVS loaded: clearAngle=%d deg (hash=%lu)", clearAngle, (unsigned long)lastRuleHash);
}

void saveClearAngleNvs() {
  prefs.begin("servocfg", false);
  prefs.putString("rule_json", storedRuleJson);
  prefs.putUInt("hash", lastRuleHash);
  prefs.end();
  LOG("Servo NVS saved: clearAngle=%d deg", clearAngle);
}

void publishJson(const String& topic, JsonDocument& doc, bool retain = false) {
  String text;
  serializeJson(doc, text);
  mqtt.publish(topic.c_str(), text.c_str(), retain);
  Serial.printf("-> %s  %s\n", topic.c_str(), text.c_str());
}

bool setServoAngle(int a) {
  if (a < 0 || a > 180) return false;
  servoAngle = a;
  servo.write(a);
  LOG("SERVO %d deg", a);
  return true;
}

bool addPeer(const uint8_t* mac) {
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = 0;
  p.ifidx   = WIFI_IF_STA;
  return esp_now_is_peer_exist(mac) ? (esp_now_mod_peer(&p) == ESP_OK) : (esp_now_add_peer(&p) == ESP_OK);
}

void handleCmd(const uint8_t* mac, const uint8_t* data, int len) {
  if (len != sizeof(EspNowPacket) || memcmp(mac, TRIGGER_MAC, 6) != 0) return;
  EspNowPacket pkt;
  memcpy(&pkt, data, sizeof(pkt));
  if (pkt.magic != ESPNOW_MAGIC || pkt.type != 1) return;
  if (pkt.angle != clearAngle) {
    Serial.printf("CSVLOG,RX_ESPNOW,%lu,%s\n", (unsigned long)pkt.sequence, pkt.method);
  }
  pendingSeq = pkt.sequence;
  pendingAngle = pkt.angle;
  memset(pendingMethod, 0, sizeof(pendingMethod));
  strncpy(pendingMethod, pkt.method, sizeof(pendingMethod) - 1);
  pendingCmd = true;
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int l) { handleCmd(info->src_addr, d, l); }
#else
void onRecv(const uint8_t* mac, const uint8_t* d, int l) { handleCmd(mac, d, l); }
#endif

void sendAck(uint32_t seq, const char* method, int16_t angle, uint8_t ok) {
  if (!espNowReady) return;
  EspNowPacket ack = { ESPNOW_MAGIC, 2, seq, {0}, angle, 0, 0, ok };
  strncpy(ack.method, method, sizeof(ack.method) - 1);
  esp_now_send(TRIGGER_MAC, (uint8_t*)&ack, sizeof(ack));
}

void reportFirmwareVersion() {
  JsonDocument doc;
  doc["title"] = FW_TITLE;
  doc["version"] = FW_VERSION;
  doc["board"] = FW_BOARD;
  doc["mac"] = WiFi.macAddress();
  publishJson(topicFirmware, doc);
}

void reportOtaState(const char* state, int progress = -1, const String& error = "") {
  JsonDocument doc;
  doc["update"] = otaUpdateId;
  doc["state"] = state;
  if (progress >= 0) doc["progress"] = progress;
  if (error.length()) doc["error"] = error;
  publishJson(topicFirmware, doc);
  mqtt.loop();
}

void onOtaProgress(int current, int total) {
  int percent = total > 0 ? (int)((long long)current * 100 / total) : 0;
  if (percent >= otaLastPercent + 10 || percent == 100) {
    otaLastPercent = percent;
    reportOtaState("DOWNLOADING", percent);
  }
}

void runOta() {
  LOG("OTA: downloading %s", otaUrl.c_str());
  otaLastPercent = -1;
  reportOtaState("DOWNLOADING", 0);

  httpUpdate.rebootOnUpdate(false);
  httpUpdate.onProgress(onOtaProgress);
  t_httpUpdate_return result;
  if (otaUrl.startsWith("https://")) {
    WiFiClientSecure https;
    https.setCACert(ROOT_CA);
    result = httpUpdate.update(https, otaUrl);
  } else {
#if USE_TLS
    reportOtaState("FAILED", -1, "Refusing http:// download in TLS mode");
    otaUpdateId = 0;
    return;
#else
    WiFiClient http;
    result = httpUpdate.update(http, otaUrl);
#endif
  }

  if (result == HTTP_UPDATE_OK) {
    reportOtaState("DOWNLOADED");
    reportOtaState("VERIFIED");
    reportOtaState("UPDATING");
    for (int i = 0; i < 10; i++) { mqtt.loop(); delay(50); }
    ESP.restart();
  } else {
    String error = result == HTTP_UPDATE_NO_UPDATES ? String("Server sent no update")
                                                    : httpUpdate.getLastErrorString();
    LOG("OTA failed: %s", error.c_str());
    reportOtaState("FAILED", -1, error);
  }
  otaUpdateId = 0;
}

void setLamp(bool on) {
  lampOn = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
}

void sendTelemetry() {
  JsonDocument doc;
  doc["chip_temperature"] = temperatureRead();
  doc["rssi"] = WiFi.RSSI();
  doc["lamp"] = lampOn ? 1 : 0;
  doc["servo_angle"] = servoAngle;
  publishJson(topicTelemetry, doc);
}

void handleDesired(JsonDocument& desired) {
  if (!desired["lamp"].isNull()) {
    setLamp(desired["lamp"].as<float>() >= 0.5);
    JsonDocument out;
    out["lamp"] = lampOn ? 1 : 0;
    publishJson(topicTelemetry, out);
  }
  if (!desired["servo_angle"].isNull()) {
    int a = desired["servo_angle"].as<int>();
    if (a != clearAngle) {
      Serial.printf("CSVLOG,RX_MQTT,desired,servo_angle\n");
    }
    bool ok = setServoAngle(a);
    if (a != clearAngle) {
      Serial.printf("CSVLOG,ACT_MQTT,desired,servo_angle,%d\n", ok ? 1 : 0);
    } else if (ok) {
      Serial.printf("CSVLOG,CLEAR_%d,MQTT\n", clearAngle);
    }
  }
  sendTelemetry();
}

template <typename T>
long secondsExpired(const T& command) {
  long expiresAt = command["expires_at"] | 0L;
  if (expiresAt <= 0 || !clockIsSet()) return 0;
  long late = (long)time(nullptr) - expiresAt;
  return late > CLOCK_TOLERANCE_S ? late : 0;
}

void handleCommand(const String& id, JsonDocument& command) {
  const char* method = command["method"] | "";
  long late = secondsExpired(command);
  if (late > 0) return;

  JsonDocument result;
  if (strcmp(method, "ota") == 0) {
    long update = command["params"]["update"] | 0L;
    const char* version = command["params"]["version"] | "";
    const char* title = command["params"]["title"] | "";
    if (update == lastOtaUpdateId) return;
    if (strcmp(version, FW_VERSION) == 0 && strcasecmp(title, FW_TITLE) == 0) {
      result["success"] = false;
      result["error"] = String("Already running ") + FW_TITLE + " " + FW_VERSION;
    } else if (otaUpdateId != 0) {
      result["success"] = false;
      result["error"] = "Another update is running";
    } else {
      otaUpdateId = lastOtaUpdateId = update;
      otaUrl = String(command["params"]["url"] | "");
      result["success"] = true;
      result["message"] = "Update accepted";
    }
  } else if (strcmp(method, "putar_servo") == 0 || strcmp(method, "set_servo") == 0) {
    int a = clearAngle;
    if (!command["params"]["angle"].isNull()) a = command["params"]["angle"].as<int>();
    else if (!command["angle"].isNull()) a = command["angle"].as<int>();
    if (a != clearAngle) {
      Serial.printf("CSVLOG,RX_MQTT,%s,%s\n", id.c_str(), method);
    }
    bool ok = setServoAngle(a);
    if (a != clearAngle) {
      Serial.printf("CSVLOG,ACT_MQTT,%s,%s,%d\n", id.c_str(), method, ok ? 1 : 0);
    } else if (ok) {
      Serial.printf("CSVLOG,CLEAR_%d,MQTT\n", clearAngle);
    }
    result["success"] = ok;
    result["servo_angle"] = servoAngle;
    sendTelemetry();
  } else if (strcmp(method, "blink") == 0) {
    int times = command["params"]["times"] | 3;
    for (int i = 0; i < times; i++) {
      setLamp(!lampOn); delay(150);
      setLamp(!lampOn); delay(150);
    }
    result["success"] = true;
    result["blinked"] = times;
  } else if (strcmp(method, "ping") == 0) {
    result["success"] = true;
    result["uptime_ms"] = millis();
    result["version"] = FW_VERSION;
  } else {
    result["success"] = false;
    result["error"] = String("Unknown method: ") + method;
  }
  publishJson(topicCommands + id + "/response", result);
}

void handleRule(const String& ruleId, byte* payload, unsigned int length) {
  if (length == 0) return;
  uint32_t pHash = computeHash(payload, length);
  JsonDocument doc;
  JsonDocument reply;
  DeserializationError error = deserializeJson(doc, payload, length);
  reply["publish"] = error ? 0 : (long)(doc["publish"]["id"] | 0);
  reply["size"] = length;
  if (error) {
    reply["ok"] = false;
    reply["error"] = String("JSON error: ") + error.c_str();
  } else {
    JsonArray devices = doc["devices"].as<JsonArray>();
    String mine = WiFi.macAddress();
    int self = -1;
    bool anyMac = false;
    for (size_t i = 0; i < devices.size(); i++) {
      const char* mac = devices[i]["mac"] | "";
      if (*mac) anyMac = true;
      if (mine.equalsIgnoreCase(mac)) self = (int)i;
    }
    if (anyMac && self < 0) {
      reply["ok"] = false;
      reply["error"] = "MAC " + mine + " is not in the rule";
    } else {
      reply["ok"] = true;
      reply["rule"] = (const char*)(doc["name"] | "");
      if (pHash != lastRuleHash) {
        storedRuleJson = "";
        storedRuleJson.concat((const char*)payload, length);
        lastRuleHash = pHash;
        int newClr = parseClearAngleFromJson(storedRuleJson);
        if (newClr != clearAngle) {
          clearAngle = newClr;
          setServoAngle(clearAngle);
        }
        nvsSavePending = true;
      }
    }
  }
  publishJson(topicRules + ruleId + "/ack", reply);
}

void onMessage(char* topic, byte* payload, unsigned int length) {
  String t(topic);
  if (t.startsWith(topicRules)) {
    handleRule(t.substring(topicRules.length()), payload, length);
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, payload, length)) return;
  if (t == topicDesired) {
    handleDesired(doc);
  } else if (t.startsWith(topicCommands)) {
    handleCommand(t.substring(topicCommands.length()), doc);
  } else if (t == topicErrors) {
    LOG("PLATFORM REJECTED A MESSAGE: %s", (const char*)(doc["error"] | "?"));
  }
}

void connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.disconnect(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 5000) delay(200);
}

bool connectMqtt() {
  if (WiFi.status() != WL_CONNECTED) return false;
  String cid = "esp32-srv-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  if (!mqtt.connect(cid.c_str(), ACCESS_TOKEN, ACCESS_TOKEN, topicStatus.c_str(), 1, true, "offline")) {
    LOG("MQTT connect fail rc=%d", mqtt.state());
    return false;
  }
  mqtt.subscribe(topicDesired.c_str(), 1);
  mqtt.subscribe((topicCommands + "+").c_str(), 1);
  mqtt.subscribe(topicErrors.c_str(), 0);
  mqtt.subscribe((topicRules + "+").c_str(), 1);
  mqtt.publish(topicStatus.c_str(), "online", true);
  lastStatus = millis();
  reportFirmwareVersion();
  LOG("MQTT connected (Ch %d)", WiFi.channel());
  return true;
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\nFirmware %s %s (%s)\n", FW_TITLE, FW_VERSION, FW_BOARD);
  pinMode(LED_PIN, OUTPUT);
  setLamp(false);
  loadClearAngleNvs();

  String base = String(TOPIC_PREFIX) + "/" + ACCESS_TOKEN;
  topicTelemetry = base + "/telemetry";
  topicDesired   = base + "/desired";
  topicCommands  = base + "/commands/";
  topicErrors    = base + "/errors";
  topicFirmware  = base + "/firmware";
  topicStatus    = base + "/status";
  topicRules     = base + "/rules/";

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(false);

  connectWifi();
  configTime(0, 0, "pool.ntp.org", "time.google.com");
#if USE_TLS
  network.setCACert(ROOT_CA);
  network.setHandshakeTimeout(5);
#endif
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(8192);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(5);
  connectMqtt();

  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onRecv);
    espNowReady = addPeer(TRIGGER_MAC);
    LOG("ESP-NOW ready=%d | MAC=%s | Ch=%d", espNowReady, WiFi.macAddress().c_str(), WiFi.channel());
  } else {
    LOG("ESP-NOW init FAIL");
  }

  ESP32PWM::allocateTimer(2);
  servo.setPeriodHertz(50);
  servo.attach(SERVO_PIN, 500, 2400);
  setServoAngle(clearAngle);

  lastRecovery = millis();
}

void loop() {
  unsigned long now = millis();

  if (mqtt.connected()) mqtt.loop();
  if (nvsSavePending) {
    nvsSavePending = false;
    saveClearAngleNvs();
  }

  if (pendingCmd) {
    pendingCmd = false;
    bool ok = false;
    if (pendingSeq != lastHandledSeq) {
      lastHandledSeq = pendingSeq;
      ok = (strcmp(pendingMethod, "putar_servo") == 0 || strcmp(pendingMethod, "set_servo") == 0) && setServoAngle(pendingAngle);
      if (pendingAngle != clearAngle) {
        Serial.printf("CSVLOG,ACT_ESPNOW,%lu,%s,%d\n", (unsigned long)pendingSeq, pendingMethod, ok ? 1 : 0);
      } else if (ok) {
        Serial.printf("CSVLOG,CLEAR_%d,ESPNOW\n", clearAngle);
      }
    } else {
      ok = true;
    }
    sendAck(pendingSeq, pendingMethod, servoAngle, ok ? 1 : 0);
  }

  if (otaUpdateId != 0) {
    runOta();
    return;
  }

  if (!mqtt.connected() && now - lastRecovery >= RECOVER_MS) {
    lastRecovery = now;
    if (WiFi.status() != WL_CONNECTED) {
      connectWifi();
    } else if (connectMqtt()) {
      LOG("MQTT recovered");
    }
  }

  if (mqtt.connected() && now - lastStatus >= STATUS_EVERY_MS) {
    lastStatus = now;
    mqtt.publish(topicStatus.c_str(), "online", true);
  }
  if (now - lastSend >= SEND_INTERVAL_MS) {
    lastSend = now;
    sendTelemetry();
  }
}