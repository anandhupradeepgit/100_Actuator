#include <WiFi.h>
#include <PubSubClient.h>

// ================= WIFI =================
// char ssid[] = "LIGETI";
// char pass[] = "20.Ligeti.23.Veritas";
// char mqtt_server[] = "192.168.1.210";
char ssid[] = "testrob";  // WIFI_Name
char pass[] = "12345678"; // WIFI_pass
char mqtt_server[] = "10.48.48.52"; // MQTT IP Address

WiFiClient wifiClient;
PubSubClient client(wifiClient);

// ================= CHANNEL CONFIG =================
#define CHANNEL_COUNT 4

int channelNumbers[CHANNEL_COUNT] = {9,10,11,12}; // channel number 

const int dirPins[CHANNEL_COUNT]   = {13,21,22,27}; // Dir pin config
const int pwmPins[CHANNEL_COUNT]   = {26,25,33,32}; // PWM pin config
const int brakePins[CHANNEL_COUNT] = {4,18,19,23};  // breakpin pin config

char clientID[] = "HapticSleeve_ESP32_1";   // CHANGE if second ESP

// ================= SYSTEM STATE =================
float masterBpm = 60;
int masterIntensity = 255;
bool useMaster = false;

float bpm[CHANNEL_COUNT];
int intensity[CHANNEL_COUNT];

bool systemRunning = false;
bool forceStopped = false;

unsigned long lastBeat[CHANNEL_COUNT];
unsigned long pulseStart[CHANNEL_COUNT];
bool motorOn[CHANNEL_COUNT];

unsigned long pulseDuration = 120;

unsigned long scheduledStart = 0;
long timeOffset = 0;

// ================= MQTT CALLBACK =================
void callback(char* topic, byte* payload, unsigned int length) {

  String msg = "";
  for (int i = 0; i < length; i++)
    msg += (char)payload[i];

  String topicStr = String(topic);
  float value = msg.toFloat();

  Serial.println("\nMQTT:");
  Serial.println(topicStr + " -> " + msg);

  // ===== TIME SYNC =====
  if (topicStr == "haptic/time_sync") {
    timeOffset = (long)msg.toInt() - (long)millis();
    Serial.print("Time offset: ");
    Serial.println(timeOffset);
    return;
  }

  // ===== SCHEDULED START =====
  if (topicStr == "haptic/start_at") {

    forceStopped = false;

    long diff = msg.toInt() - (millis() + timeOffset);
    if (diff < 0) diff = 0;

    scheduledStart = millis() + diff;

    Serial.print("Scheduled start in ");
    Serial.print(diff);
    Serial.println(" ms");

    return;
  }

  // ===== STOP =====
  if (topicStr == "haptic/stop") {

    Serial.println("FORCE STOP");

    forceStopped = true;
    systemRunning = false;
    scheduledStart = 0;

    for (int i = 0; i < CHANNEL_COUNT; i++) {
      ledcWrite(pwmPins[i], 0);
      digitalWrite(dirPins[i], LOW);
      motorOn[i] = false;
    }

    return;
  }

  // ===== MASTER MODE =====
  if (topicStr == "haptic/use_master") {
    useMaster = (value == 1);
    Serial.print("Master mode: ");
    Serial.println(useMaster ? "ON" : "OFF");
    return;
  }

  if (topicStr == "haptic/master_bpm") {

    masterBpm = value;
    Serial.print("Master BPM: ");
    Serial.println(masterBpm);

    if (useMaster && masterBpm > 0 && !forceStopped) {

      systemRunning = true;
      unsigned long now = millis();

      for (int i = 0; i < CHANNEL_COUNT; i++)
        lastBeat[i] = now;

      Serial.println("Master auto-start");
    }

    return;
  }

  if (topicStr == "haptic/master_intensity") {
    masterIntensity = constrain(value, 0, 255);
    return;
  }

  if (topicStr == "haptic/pulse_duration") {
    pulseDuration = constrain(value, 10, 500);
    return;
  }

  // ===== INDIVIDUAL CHANNEL CONTROL =====
  if (topicStr.startsWith("haptic/channel")) {

    int underscore = topicStr.indexOf("_");
    if (underscore == -1) return;

    int ch = topicStr.substring(14, underscore).toInt();

    for (int i = 0; i < CHANNEL_COUNT; i++) {

      if (channelNumbers[i] == ch) {

        if (topicStr.endsWith("_bpm")) {

          bpm[i] = value;

          Serial.print("Channel ");
          Serial.print(ch);
          Serial.print(" BPM: ");
          Serial.println(bpm[i]);

          if (!useMaster && bpm[i] > 0 && !forceStopped) {

            systemRunning = true;
            lastBeat[i] = millis();

            Serial.println("Individual auto-start");
          }
        }

        if (topicStr.endsWith("_intensity")) {
          intensity[i] = constrain(value, 0, 255);
        }
      }
    }
  }
}

// ================= RECONNECT =================
void reconnect() {

  while (!client.connected()) {

    Serial.print("Connecting MQTT as ");
    Serial.println(clientID);

    if (client.connect(clientID)) {

      Serial.println("MQTT Connected");
      client.subscribe("haptic/#");
      Serial.println("Subscribed to haptic/#");

    } else {

      Serial.print("Failed rc=");
      Serial.println(client.state());
      delay(2000);
    }
  }
}

// ================= SETUP =================
void setup() {

  Serial.begin(115200);
  delay(1500);

  Serial.println("=== ESP32 HAPTIC START ===");

  for (int i = 0; i < CHANNEL_COUNT; i++) {

    pinMode(dirPins[i], OUTPUT);
    pinMode(brakePins[i], OUTPUT);
    digitalWrite(brakePins[i], LOW);

    ledcAttach(pwmPins[i], 10000, 8);
    ledcWrite(pwmPins[i], 0);

    bpm[i] = 60;
    intensity[i] = 255;
    motorOn[i] = false;
  }

  Serial.println("Connecting WiFi...");
  WiFi.begin(ssid, pass);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWiFi Connected");
  Serial.println(WiFi.localIP());

  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);
}

// ================= LOOP =================
void loop() {

  if (!client.connected())
    reconnect();

  client.loop();

  unsigned long now = millis();

  // ===== Scheduled Start Trigger =====
  if (scheduledStart > 0 && now >= scheduledStart && !forceStopped) {

    systemRunning = true;
    scheduledStart = 0;

    Serial.println("Scheduled start triggered");

    for (int i = 0; i < CHANNEL_COUNT; i++)
      lastBeat[i] = now;
  }

  if (!systemRunning)
    return;

  // ===== Beat Engine =====
  for (int i = 0; i < CHANNEL_COUNT; i++) {

    float activeBpm = useMaster ? masterBpm : bpm[i];
    if (activeBpm < 1) continue;

    int activeIntensity = useMaster ? masterIntensity : intensity[i];
    unsigned long interval = 60000.0 / activeBpm;

    if (!motorOn[i] && now - lastBeat[i] >= interval) {

      lastBeat[i] += interval;
      pulseStart[i] = now;
      motorOn[i] = true;

      digitalWrite(dirPins[i], HIGH);
      ledcWrite(pwmPins[i], activeIntensity);

      Serial.print("Beat channel ");
      Serial.println(i);
    }

    if (motorOn[i] && now - pulseStart[i] >= pulseDuration) {

      ledcWrite(pwmPins[i], 0);
      motorOn[i] = false;
    }
  }
}