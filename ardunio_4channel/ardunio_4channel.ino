#include <WiFiS3.h>
#include <PubSubClient.h>

char ssid[] = "testrob"; // WIFI_Name
char pass[] = "12345678"; // WIFI_pass
char mqtt_server[] = "10.48.48.52"; // MQTT IP Address

WiFiClient wifiClient;
PubSubClient client(wifiClient);

#define CHANNEL_COUNT 4

int channelNumbers[CHANNEL_COUNT] = {5,6,7,8}; // channel number 
const int dirPins[CHANNEL_COUNT]   = {12,13,5,6}; // Dir pin config
const int pwmPins[CHANNEL_COUNT]   = {3,11,0,4};  // PWM pin config
const int brakePins[CHANNEL_COUNT] = {9,8,1,2}; // breakpin pin config

char clientID[] = "HapticSleeve_Arduino"; // ClientID

float masterBpm=60;
int masterIntensity=255;
bool useMaster=false;

float bpm[CHANNEL_COUNT];
int intensity[CHANNEL_COUNT];

bool systemRunning=false;
bool forceStopped=false;

unsigned long lastBeat[CHANNEL_COUNT];
unsigned long pulseStart[CHANNEL_COUNT];
bool motorOn[CHANNEL_COUNT];

unsigned long pulseDuration=120;
unsigned long scheduledStart=0;
long timeOffset=0;

// ================= CALLBACK =================
void callback(char* topic, byte* payload, unsigned int length){

  String msg="";
  for(unsigned int i=0;i<length;i++)
    msg+=(char)payload[i];

  String topicStr=String(topic);
  float value=msg.toFloat();

  Serial.println("\nMQTT:");
  Serial.println(topicStr+" -> "+msg);

  if(topicStr=="haptic/time_sync"){
    timeOffset=(long)msg.toInt()-(long)millis();
    return;
  }

  if(topicStr=="haptic/start_at"){
    forceStopped=false;
    long diff=msg.toInt()-(millis()+timeOffset);
    if(diff<0) diff=0;
    scheduledStart=millis()+diff;
    return;
  }

  if(topicStr=="haptic/stop"){
    Serial.println("FORCE STOP");
    forceStopped=true;
    systemRunning=false;
    scheduledStart=0;
    for(int i=0;i<CHANNEL_COUNT;i++){
      analogWrite(pwmPins[i],0);
      digitalWrite(dirPins[i],LOW);
      motorOn[i]=false;
    }
    return;
  }

  if(topicStr=="haptic/use_master") useMaster=(value==1);

  if(topicStr=="haptic/master_bpm"){
    masterBpm=value;
    if(useMaster && masterBpm>0 && !forceStopped){
      systemRunning=true;
      for(int i=0;i<CHANNEL_COUNT;i++)
        lastBeat[i]=millis();
    }
  }

  if(topicStr=="haptic/master_intensity")
    masterIntensity=constrain(value,0,255);

  if(topicStr=="haptic/pulse_duration")
    pulseDuration=constrain(value,10,500);

  if(topicStr.startsWith("haptic/channel")){
    int underscore=topicStr.indexOf("_");
    int ch=topicStr.substring(14,underscore).toInt();
    for(int i=0;i<CHANNEL_COUNT;i++){
      if(channelNumbers[i]==ch){
        if(topicStr.endsWith("_bpm")){
          bpm[i]=value;
          if(!useMaster && bpm[i]>0 && !forceStopped){
            systemRunning=true;
            lastBeat[i]=millis();
          }
        }
        if(topicStr.endsWith("_intensity"))
          intensity[i]=constrain(value,0,255);
      }
    }
  }
}

// ================= SETUP =================
void setup(){

  Serial.begin(115200);

  for(int i=0;i<CHANNEL_COUNT;i++){
    pinMode(dirPins[i],OUTPUT);
    pinMode(pwmPins[i],OUTPUT);
    pinMode(brakePins[i],OUTPUT);
    bpm[i]=60;
    intensity[i]=255;
  }

  int status=WL_IDLE_STATUS;
  while(status!=WL_CONNECTED){
    status=WiFi.begin(ssid,pass);
    delay(2000);
  }

  while(WiFi.localIP()==IPAddress(0,0,0,0))
    delay(500);

  Serial.println("WiFi OK");
  Serial.println(WiFi.localIP());

  client.setServer(mqtt_server,1883);
  client.setCallback(callback);
}

// ================= LOOP =================
void loop(){

  if(!client.connected()){
    while(!client.connected()){
      if(client.connect(clientID))
        client.subscribe("haptic/#");
      else delay(2000);
    }
  }

  client.loop();

  unsigned long now=millis();

 if (scheduledStart > 0 && now >= scheduledStart && !forceStopped) {

    systemRunning = true;
    scheduledStart = 0;

    Serial.println("[SCHEDULED START TRIGGERED]");

    unsigned long nowTime = millis();

    if (useMaster) {

        // Start master mode
        for (int i = 0; i < CHANNEL_COUNT; i++)
            lastBeat[i] = nowTime;

        Serial.println("Master mode started");

    } else {

        // Start only channels with BPM > 0
        for (int i = 0; i < CHANNEL_COUNT; i++) {

            if (bpm[i] > 0) {
                lastBeat[i] = nowTime;
                Serial.print("Channel ");
                Serial.print(i);
                Serial.println(" started");
            }
        }

        Serial.println("Individual mode started");
    }
}

  if(!systemRunning) return;

  for(int i=0;i<CHANNEL_COUNT;i++){

    float activeBpm=useMaster?masterBpm:bpm[i];
    if(activeBpm<1) continue;

    int activeIntensity=useMaster?masterIntensity:intensity[i];
    unsigned long interval=60000.0/activeBpm;

    if(!motorOn[i] && now-lastBeat[i]>=interval){
      lastBeat[i]+=interval;
      pulseStart[i]=now;
      motorOn[i]=true;
      digitalWrite(dirPins[i],HIGH);
      analogWrite(pwmPins[i],activeIntensity);
    }

    if(motorOn[i] && now-pulseStart[i]>=pulseDuration){
      analogWrite(pwmPins[i],0);
      motorOn[i]=false;
    }
  }
}