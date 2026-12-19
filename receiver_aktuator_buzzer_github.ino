#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_arduino_version.h>

#define FW_TITLE   "receiver_aktuator_buzzer"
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

#define BUZZER_PIN 25
#define LED_PIN    2
const unsigned long RECOVER_MS = 15000UL, SEND_INTERVAL_MS = 10000UL, STATUS_EVERY_MS = 5UL * 60 * 1000;
const long CLOCK_TOLERANCE_S = 2;

const uint8_t TRIGGER_MAC[6] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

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

#if USE_TLS
WiFiClientSecure network;
#else
WiFiClient network;
#endif
PubSubClient mqtt(network);

String topicTelemetry, topicDesired, topicCommands, topicErrors, topicFirmware, topicStatus, topicRules;
bool lampOn = false, buzzerOnState = false, beepActive = false, espNowReady = false;
unsigned long beepUntil = 0, lastSend = 0, lastStatus = 0, lastRecovery = 0;

volatile bool pendingCmd = false;
volatile uint32_t pendingSeq = 0;
volatile uint16_t pendingFreq = 2000, pendingDur = 1000;
char pendingMethod[20] = {0};
uint32_t lastHandledSeq = 0;

bool clockIsSet() { return time(nullptr) > 1700000000; }

void publishJson(const String& topic, JsonDocument& doc, bool retain = false) {
  String text;
  serializeJson(doc, text);
  mqtt.publish(topic.c_str(), text.c_str(), retain);
  Serial.printf("-> %s  %s\n", topic.c_str(), text.c_str());
}

void beepBuzzer(int dur) {
  dur = constrain(dur, 1, 5000);
  digitalWrite(BUZZER_PIN, HIGH);
  buzzerOnState = true;
  beepActive = true;
  beepUntil = millis() + (unsigned long)dur;
  LOG("BEEP %d ms", dur);
}

void setBuzzer(bool on) {
  beepActive = false;
  buzzerOnState = on;
  digitalWrite(BUZZER_PIN, on ? HIGH : LOW);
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
  Serial.printf("CSVLOG,RX_ESPNOW,%lu,%s\n", (unsigned long)pkt.sequence, pkt.method);
  pendingSeq = pkt.sequence;
  pendingFreq = pkt.frequency;
  pendingDur = pkt.durationMs;
  memset(pendingMethod, 0, sizeof(pendingMethod));
  strncpy(pendingMethod, pkt.method, sizeof(pendingMethod) - 1);
  pendingCmd = true;
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int l) { handleCmd(info->src_addr, d, l); }
#else
void onRecv(const uint8_t* mac, const uint8_t* d, int l) { handleCmd(mac, d, l); }
#endif

void sendAck(uint32_t seq, const char* method, uint16_t freq, uint16_t dur, uint8_t ok) {
  if (!espNowReady) return;
  EspNowPacket ack = { ESPNOW_MAGIC, 2, seq, {0}, 0, freq, dur, ok };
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

void sendTelemetry() {
  JsonDocument doc;
  doc["chip_temperature"] = temperatureRead();
  doc["rssi"] = WiFi.RSSI();
  doc["lamp"] = lampOn ? 1 : 0;
  doc["buzzer"] = buzzerOnState ? 1 : 0;
  publishJson(topicTelemetry, doc);
}

void handleDesired(JsonDocument& desired) {
  if (!desired["lamp"].isNull()) {
    lampOn = desired["lamp"].as<float>() >= 0.5;
    digitalWrite(LED_PIN, lampOn);
  }
  if (!desired["buzzer"].isNull()) setBuzzer(desired["buzzer"].as<float>() >= 0.5);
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
  if (strcmp(method, "bunyi_buzzer") == 0 || strcmp(method, "beep") == 0) {
    Serial.printf("CSVLOG,RX_MQTT,%s,%s\n", id.c_str(), method);
    int d = 1000;
    if (!command["params"]["duration_ms"].isNull()) d = command["params"]["duration_ms"].as<int>();
    else if (!command["duration_ms"].isNull()) d = command["duration_ms"].as<int>();
    beepBuzzer(d);
    Serial.printf("CSVLOG,ACT_MQTT,%s,%s,1\n", id.c_str(), method);
    result["success"] = true;
    result["buzzer"] = 1;
  } else if (strcmp(method, "buzzer_on") == 0) {
    setBuzzer(true);
    result["success"] = true;
    result["buzzer"] = 1;
  } else if (strcmp(method, "buzzer_off") == 0) {
    setBuzzer(false);
    result["success"] = true;
    result["buzzer"] = 0;
  } else if (strcmp(method, "blink") == 0) {
    int times = command["params"]["times"] | 3;
    for (int i = 0; i < times; i++) {
      lampOn = !lampOn; digitalWrite(LED_PIN, lampOn); delay(150);
      lampOn = !lampOn; digitalWrite(LED_PIN, lampOn); delay(150);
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
  String cid = "esp32-buz-" + String((uint32_t)ESP.getEfuseMac(), HEX);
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
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  digitalWrite(BUZZER_PIN, LOW);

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
  lastRecovery = millis();
}

void loop() {
  unsigned long now = millis();
  if (mqtt.connected()) mqtt.loop();

  if (beepActive && (long)(now - beepUntil) >= 0) setBuzzer(false);

  if (pendingCmd) {
    pendingCmd = false;
    bool ok = false;
    if (pendingSeq != lastHandledSeq) {
      lastHandledSeq = pendingSeq;
      if (strcmp(pendingMethod, "bunyi_buzzer") == 0 || strcmp(pendingMethod, "beep") == 0) {
        beepBuzzer(pendingDur ? pendingDur : 1000);
        ok = true;
        Serial.printf("CSVLOG,ACT_ESPNOW,%lu,%s,1\n", (unsigned long)pendingSeq, pendingMethod);
      }
    } else {
      ok = true;
    }
    sendAck(pendingSeq, pendingMethod, pendingFreq, pendingDur, ok ? 1 : 0);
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