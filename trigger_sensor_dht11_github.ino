#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <DHT.h>
#include <time.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_arduino_version.h>

#define FW_TITLE   "trigger_sensor_dht11"
#define FW_VERSION "3.0.0"
#define FW_BOARD   "esp32"
#define LOG(fmt, ...) Serial.printf("[%lu] " fmt "\n", millis(), ##__VA_ARGS__)

const char* WIFI_SSID     = "ISI_SSID";
const char* WIFI_PASSWORD = "ISI_PASSWORD";
const char* MQTT_HOST     = "ISI_MQTT_HOST";
const uint16_t MQTT_PORT  = ISI_MQTT_PORT;
const char* TOPIC_PREFIX  = "ISI_TOPIC_PREFIX";
const char* ACCESS_TOKEN  = "ISI_ACCESS_TOKEN";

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

#define DHT_PIN  4
#define DHT_TYPE DHT11
#define LED_PIN  2
DHT dht(DHT_PIN, DHT_TYPE);
Preferences prefs;

const uint8_t SERVO_MAC[6]  = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
const uint8_t BUZZER_MAC[6] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

const unsigned long OFFLINE_GRACE_MS = 30000;
const unsigned long ONLINE_STABLE_MS = 15000;
const unsigned long CHECK_MS = 1000, RECOVER_MS = 15000, SEND_MS = 10000, STATUS_MS = 300000UL;
const unsigned long RETRY_MS = 300;
const uint8_t RETRY_MAX = 10;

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

struct Cmd {
  const uint8_t* mac;
  volatile bool active;
  uint32_t seq;
  uint8_t tries;
  char method[20];
  int16_t angle;
  uint16_t freq, dur;
};

struct ActionSet {
  bool hasServo = false;
  int16_t servoAngle = 90;
  bool hasBuzzer = false;
  uint16_t buzzerFreq = 2000;
  uint16_t buzzerDur = 1000;
};

String storedRuleJson = "";
uint32_t storedRuleHash = 0;
volatile bool nvsSavePending = false;

enum CommMode { MODE_MQTT, MODE_ESPNOW };
enum RuleSent { SENT_NONE, SENT_ON, SENT_OFF };

CommMode commMode = MODE_MQTT;
RuleSent sessionRule = SENT_NONE;
bool localRuleActive = false, lampOn = false, espNowReady = false;
uint32_t seqCounter = 0;
unsigned long lastSend = 0, lastCheck = 0, lastRecover = 0, lastStatus = 0, lastTry = 0;
unsigned long offlineSince = 0, onlineSince = 0;

WiFiClientSecure net;
PubSubClient mqtt(net);
String topicTelemetry, topicDesired, topicCommands, topicErrors, topicFirmware, topicStatus, topicRules;

#define ESPNOW_MAGIC 0xA55A2026
Cmd cmdServo  = { SERVO_MAC,  false, 0, 0, "", 0, 0, 0 };
Cmd cmdBuzzer = { BUZZER_MAC, false, 0, 0, "", 0, 0, 0 };

bool clockIsSet() { return time(nullptr) > 1700000000; }

uint32_t computeHash(const uint8_t* data, size_t len) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; i++) {
    h ^= data[i];
    h *= 16777619u;
  }
  return h;
}

void loadRuleFromNvs() {
  prefs.begin("ecarule", true);
  storedRuleJson = prefs.getString("rule_json", "");
  storedRuleHash = prefs.getUInt("hash", 0);
  prefs.end();
  if (storedRuleJson.length() > 0) {
    LOG("NVS rule loaded (len=%u, hash=%lu): %s",
        storedRuleJson.length(), (unsigned long)storedRuleHash, storedRuleJson.c_str());
  } else {
    LOG("NVS rule kosong (menunggu publish dari topik rules)");
  }
}

void saveRuleToNvs() {
  prefs.begin("ecarule", false);
  size_t w = prefs.putString("rule_json", storedRuleJson);
  prefs.putUInt("hash", storedRuleHash);
  prefs.end();
  if (w == 0) LOG("NVS GAGAL tulis rule (len=%u)", storedRuleJson.length());
  else LOG("NVS rule tersimpan (len=%u, hash=%lu)",
      storedRuleJson.length(), (unsigned long)storedRuleHash);
}

bool compareValue(float sensorVal, const String& op, float targetVal) {
  if (op == ">=" || op == "gte") return sensorVal >= targetVal;
  if (op == "<=" || op == "lte") return sensorVal <= targetVal;
  if (op == ">"  || op == "gt")  return sensorVal > targetVal;
  if (op == "<"  || op == "lt")  return sensorVal < targetVal;
  if (op == "==" || op == "=" || op == "eq") return fabsf(sensorVal - targetVal) < 0.001f;
  if (op == "!=" || op == "neq") return fabsf(sensorVal - targetVal) >= 0.001f;
  return false;
}

// ===== Parser skema "iot-platform.rule" v1 (eca.when / eca.clear / actions[].run_on) =====
// when/clear = array GRUP; tiap grup = AND dari kondisi; antar grup = OR (asumsi, perlu verifikasi ke rule engine platform)
static bool evalLeaf(JsonObjectConst c, float t, float h) {
  if (c["threshold"].isNull()) return false;           // fail-closed
  String v((const char*)(c["variable"] | ""));
  String o((const char*)(c["operator"] | ""));
  v.trim(); v.toLowerCase(); o.trim(); o.toLowerCase();
  float th = c["threshold"].as<float>();
  if (v == "temperature") return compareValue(t, o, th);
  if (v == "humidity")    return compareValue(h, o, th);
  LOG("PARSE: variable tidak dikenal: %s", v.c_str());
  return false;
}

static bool evalGroups(JsonArrayConst groups, float t, float h, bool& has) {
  bool any = false;
  for (JsonVariantConst g : groups) {
    if (!g.is<JsonArrayConst>()) continue;
    bool all = true, n = false;
    for (JsonVariantConst c : g.as<JsonArrayConst>()) {
      n = true;
      if (!evalLeaf(c.as<JsonObjectConst>(), t, h)) all = false;
    }
    if (n) { has = true; any = any || all; }
  }
  return has && any;
}

static void collectByRunOn(JsonArrayConst actions, const char* runOn, ActionSet& out) {
  for (JsonVariantConst v : actions) {
    JsonObjectConst a = v.as<JsonObjectConst>();
    if (strcmp((const char*)(a["run_on"] | ""), runOn) != 0) continue;
    if (strcmp((const char*)(a["kind"] | ""), "SEND_COMMAND") != 0) continue;
    const char* m = a["method"] | "";
    if (strcmp(m, "putar_servo") == 0) {
      int ang = a["params"]["angle"] | -1;
      if (ang >= 0 && ang <= 180) { out.hasServo = true; out.servoAngle = (int16_t)ang; }
    } else if (strcmp(m, "bunyi_buzzer") == 0) {
      out.hasBuzzer = true;
      out.buzzerFreq = a["params"]["frequency"] | 2000;
      out.buzzerDur  = a["params"]["duration_ms"] | 1000;
    }
  }
}

void publishJson(const String& topic, JsonDocument& doc, bool retain = false) {
  String text;
  serializeJson(doc, text);
  mqtt.publish(topic.c_str(), text.c_str(), retain);
}

bool addPeer(const uint8_t* mac) {
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = 0;
  p.ifidx   = WIFI_IF_STA;
  return esp_now_is_peer_exist(mac) ? (esp_now_mod_peer(&p) == ESP_OK) : (esp_now_add_peer(&p) == ESP_OK);
}

void handleAck(const uint8_t* mac, const uint8_t* data, int len) {
  if (len != sizeof(EspNowPacket)) return;
  EspNowPacket pkt;
  memcpy(&pkt, data, sizeof(pkt));
  if (pkt.magic != ESPNOW_MAGIC || pkt.type != 2) return;
  Cmd* c = nullptr;
  if (memcmp(mac, SERVO_MAC, 6) == 0) c = &cmdServo;
  else if (memcmp(mac, BUZZER_MAC, 6) == 0) c = &cmdBuzzer;
  if (c && c->active && c->seq == pkt.sequence) {
    c->active = false;
    Serial.printf("CSVLOG,ACK_ESPNOW,%lu,%s,%u\n", (unsigned long)pkt.sequence, c->method, pkt.success);
    LOG("ACK %s seq=%lu ok=%u", c->method, (unsigned long)pkt.sequence, pkt.success);
  }
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int l) { handleAck(info->src_addr, d, l); }
#else
void onRecv(const uint8_t* mac, const uint8_t* d, int l) { handleAck(mac, d, l); }
#endif

void startCmd(Cmd& c, const char* method, int angle, int freq, int dur) {
  memset(c.method, 0, sizeof(c.method));
  strncpy(c.method, method, sizeof(c.method) - 1);
  c.angle = angle;
  c.freq = freq;
  c.dur = dur;
  c.seq = ++seqCounter;
  c.tries = 0;
  c.active = true;
}

void sendCmd(Cmd& c) {
  EspNowPacket pkt = { ESPNOW_MAGIC, 1, c.seq, {0}, c.angle, c.freq, c.dur, 0 };
  strncpy(pkt.method, c.method, sizeof(pkt.method) - 1);
  if (c.tries == 0) {
    Serial.printf("CSVLOG,TX_ESPNOW,%lu,%s,%d\n", (unsigned long)c.seq, c.method, c.angle);
  }
  if (esp_now_send(c.mac, (uint8_t*)&pkt, sizeof(pkt)) != ESP_OK) LOG("SEND FAIL %s", c.method);
  c.tries++;
}

void serviceEspNow() {
  if (!espNowReady || millis() - lastTry < RETRY_MS) return;
  lastTry = millis();
  Cmd* list[2] = { &cmdServo, &cmdBuzzer };
  for (Cmd* c : list) {
    if (!c->active) continue;
    if (c->tries >= RETRY_MAX) { c->active = false; LOG("TIMEOUT %s", c->method); continue; }
    sendCmd(*c);
  }
}

void cancelPending() {
  cmdServo.active = false;
  cmdBuzzer.active = false;
}

void dispatchActions(bool active, const ActionSet& acts) {
  if (!espNowReady) return;
  RuleSent want = active ? SENT_ON : SENT_OFF;
  if (want == sessionRule) return;
  sessionRule = want;

  if (active) {
    if (acts.hasServo) startCmd(cmdServo, "putar_servo", acts.servoAngle, 0, 0);
    if (acts.hasBuzzer) startCmd(cmdBuzzer, "bunyi_buzzer", 0, acts.buzzerFreq, acts.buzzerDur);
    LOG("RULE ON dikirim via ESP-NOW (servo=%d, buzzer=%ums)", acts.servoAngle, acts.buzzerDur);
  } else {
    cmdBuzzer.active = false;
    if (acts.hasServo) startCmd(cmdServo, "putar_servo", acts.servoAngle, 0, 0);
    if (acts.hasBuzzer) startCmd(cmdBuzzer, "bunyi_buzzer", 0, acts.buzzerFreq, acts.buzzerDur);
    LOG("RULE OFF dikirim via ESP-NOW (servo=%d)", acts.servoAngle);
  }
}

void enterEspNow() {
  commMode = MODE_ESPNOW;
  localRuleActive = false;
  sessionRule = SENT_NONE;
  cancelPending();
  Serial.printf("CSVLOG,MODE,ESPNOW\n");
  LOG("MODE_ESPNOW (MQTT offline >= %lu s)", OFFLINE_GRACE_MS / 1000);
}

void enterMqtt() {
  commMode = MODE_MQTT;
  localRuleActive = false;
  sessionRule = SENT_NONE;
  cancelPending();
  Serial.printf("CSVLOG,MODE,MQTT\n");
  LOG("MODE_MQTT (MQTT stabil >= %lu s)", ONLINE_STABLE_MS / 1000);
}

void sendTelemetry(float t, float h) {
  JsonDocument doc;
  doc["chip_temperature"] = temperatureRead();
  doc["rssi"] = WiFi.RSSI();
  doc["lamp"] = lampOn ? 1 : 0;
  doc["temperature"] = t;
  doc["humidity"] = h;
  publishJson(topicTelemetry, doc);
}

void onMqtt(char* topic, byte* payload, unsigned int len) {
  String t(topic);
  if (t.startsWith(topicRules)) {
    if (len == 0) return;
    uint32_t pHash = computeHash(payload, len);
    JsonDocument doc, rep;
    DeserializationError err = deserializeJson(doc, payload, len);
    rep["publish"] = err ? 0 : (long)(doc["publish"]["id"] | 0);
    rep["size"] = len;
    rep["ok"] = !err;
    if (!err) {
      rep["rule"] = (const char*)(doc["name"] | "");
      if (pHash != storedRuleHash) {
        storedRuleJson = "";
        storedRuleJson.concat((const char*)payload, len);
        storedRuleHash = pHash;
        nvsSavePending = true;
      }
    }
    publishJson(topicRules + t.substring(topicRules.length()) + "/ack", rep);
    return;
  }

  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return;

  if (t == topicDesired) {
    if (!doc["lamp"].isNull()) {
      lampOn = doc["lamp"].as<float>() >= 0.5;
      digitalWrite(LED_PIN, lampOn);
      JsonDocument out;
      out["lamp"] = lampOn ? 1 : 0;
      publishJson(topicTelemetry, out);
    }
  } else if (t.startsWith(topicCommands)) {
    long expAt = doc["expires_at"] | 0L;
    if (expAt > 0 && clockIsSet() && ((long)time(nullptr) - expAt) > 2) return;
    const char* m = doc["method"] | "";
    JsonDocument res;
    if (strcmp(m, "blink") == 0) {
      int n = doc["params"]["times"] | 3;
      for (int i = 0; i < n; i++) { digitalWrite(LED_PIN, HIGH); delay(150); digitalWrite(LED_PIN, LOW); delay(150); }
      res["success"] = true;
      res["blinked"] = n;
    } else if (strcmp(m, "ping") == 0) {
      res["success"] = true;
      res["uptime_ms"] = millis();
      res["version"] = FW_VERSION;
    } else {
      res["success"] = false;
      res["error"] = "Unknown method";
    }
    publishJson(topicCommands + t.substring(topicCommands.length()) + "/response", res);
  } else if (t == topicErrors) {
    LOG("PLATFORM REJECTED A MESSAGE: %s", (const char*)(doc["error"] | "?"));
  }
}

bool connectMqtt() {
  if (WiFi.status() != WL_CONNECTED) return false;
  String cid = "esp32-trg-" + String((uint32_t)ESP.getEfuseMac(), HEX);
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

  JsonDocument fw;
  fw["title"] = FW_TITLE;
  fw["version"] = FW_VERSION;
  fw["board"] = FW_BOARD;
  fw["mac"] = WiFi.macAddress();
  publishJson(topicFirmware, fw);
  LOG("MQTT connected (Ch %d)", WiFi.channel());
  return true;
}

void evaluateLocalRule(float t, float h) {
  if (storedRuleJson.length() == 0) {
    LOG("Skip evaluasi lokal: belum ada rule di NVS");
    return;
  }

  JsonDocument doc;
  if (deserializeJson(doc, storedRuleJson)) {
    LOG("Gagal parse JSON rule dari NVS");
    return;
  }

  JsonObjectConst eca = doc["eca"].as<JsonObjectConst>();
  JsonArrayConst whenG    = eca["when"].as<JsonArrayConst>();
  JsonArrayConst clearG   = eca["clear"].as<JsonArrayConst>();
  JsonArrayConst actionsA = doc["actions"].as<JsonArrayConst>();

  bool hasActCond = false, hasClrCond = false;
  bool actMatched = evalGroups(whenG, t, h, hasActCond);
  bool clrMatched = evalGroups(clearG, t, h, hasClrCond);

  LOG("EVAL T=%.1f H=%.0f hasAct=%d actOK=%d hasClr=%d clrOK=%d active=%d",
      t, h, hasActCond, actMatched, hasClrCond, clrMatched, localRuleActive);
  if (!hasActCond) { LOG("PARSE GAGAL: eca.when tidak terbaca dari rule NVS"); return; }

  bool before = localRuleActive;
  if (!localRuleActive) {
    if (actMatched) localRuleActive = true;
  } else {
    if (hasClrCond) {
      if (clrMatched) localRuleActive = false;
    } else if (!actMatched) {
      localRuleActive = false;
    }
  }

  if (localRuleActive != before) {
    ActionSet acts;
    collectByRunOn(actionsA, localRuleActive ? "ACTIVATE" : "CLEAR", acts);
    LOG("RULE %s (T=%.1f H=%.0f)", localRuleActive ? "ON" : "OFF", t, h);
    Serial.printf("CSVLOG,RULE_%s,%.2f,%.2f,ESPNOW\n", localRuleActive ? "ON" : "OFF", t, h);
    dispatchActions(localRuleActive, acts);
  }
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\nFirmware %s %s (%s)\n", FW_TITLE, FW_VERSION, FW_BOARD);
  pinMode(LED_PIN, OUTPUT);
  dht.begin();
  loadRuleFromNvs();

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

  net.setCACert(ROOT_CA);
  net.setHandshakeTimeout(5);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqtt);
  mqtt.setBufferSize(8192);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(5);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) delay(300);
  if (WiFi.status() == WL_CONNECTED) configTime(0, 0, "pool.ntp.org", "time.google.com");
  connectMqtt();

  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onRecv);
    espNowReady = addPeer(SERVO_MAC) && addPeer(BUZZER_MAC);
    LOG("ESP-NOW ready=%d | MAC=%s | Ch=%d", espNowReady, WiFi.macAddress().c_str(), WiFi.channel());
  } else {
    LOG("ESP-NOW init FAIL");
  }

  unsigned long now = millis();
  if (mqtt.connected()) onlineSince = now; else offlineSince = now;
  lastRecover = now;
}

void loop() {
  unsigned long now = millis();

  if (mqtt.connected()) mqtt.loop();
  if (nvsSavePending) {
    nvsSavePending = false;
    saveRuleToNvs();
  }

  bool online = mqtt.connected();
  if (online) {
    if (onlineSince == 0) onlineSince = now;
    offlineSince = 0;
  } else {
    onlineSince = 0;
    if (offlineSince == 0) offlineSince = now;
  }

  if (now - lastCheck >= CHECK_MS) {
    lastCheck = now;
    if (commMode == MODE_MQTT) {
      if (!online && offlineSince && now - offlineSince >= OFFLINE_GRACE_MS) enterEspNow();
    } else {
      if (online && onlineSince && now - onlineSince >= ONLINE_STABLE_MS) enterMqtt();
    }
  }

  if (!online && now - lastRecover >= RECOVER_MS) {
    lastRecover = now;
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect(false);
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      LOG("WiFi reconnect dimulai");
    } else if (connectMqtt()) {
      LOG("MQTT recovered");
    }
  }

  if (commMode == MODE_ESPNOW) serviceEspNow();

  if (online && now - lastStatus >= STATUS_MS) {
    lastStatus = now;
    mqtt.publish(topicStatus.c_str(), "online", true);
  }

  if (now - lastSend >= SEND_MS) {
    lastSend = now;
    float t = dht.readTemperature(), h = dht.readHumidity();
    if (isnan(t) || isnan(h)) { LOG("DHT read error"); return; }
    LOG("DHT T=%.1f H=%.0f mode=%s", t, h, commMode == MODE_MQTT ? "MQTT" : "ESPNOW");

    if (commMode == MODE_MQTT) {
      if (online) {
        Serial.printf("CSVLOG,TX_MQTT,%.2f,%.2f\n", t, h);
        sendTelemetry(t, h);
      }
    } else {
      evaluateLocalRule(t, h);
    }
  }
}