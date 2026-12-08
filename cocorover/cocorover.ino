// CocoRover, powered by FikraKit
// ESP32-C3 + Mini L298N (MX1508), 1 x 18650 with a charger + 5 V step-up module
//
// CocoRover Basic   : drives.
// CocoRover Premium : also has a face (0.96" SSD1306 OLED) and talks
//                     (MAX98357A amplifier + small speaker).
//
// The robot makes its own Wi-Fi. A phone joins it (the PIN is the Wi-Fi
// password) and the control page opens, or the phone opens
// http://cocorover.local or http://192.168.4.1
// The web flasher writes the robot's name, PIN and model.
//
// Arduino IDE settings (esp32 by Espressif, version 3.x):
//   Board            : ESP32C3 Dev Module
//   USB CDC On Boot  : Enabled   (boards with native USB, e.g. Super Mini)
//                      Disabled  (boards with a CH340 / CP2102 chip)
//   Partition Scheme : Huge APP (3MB No OTA/1MB SPIFFS)
//   Then: Sketch > Export Compiled Binary  ->  use the *.merged.bin file

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <ESP_I2S.h>
#include <esp_partition.h>

#include "face.h"    // the OLED face
#include "page.h"    // the control page
#include "voice.h"   // what the robot says (made by tools/make_voice.py)

// Used only when nothing has been written by the web flasher yet.
const char *DEFAULT_NAME = "CocoRover";
const char *DEFAULT_PIN = "12345678";

const int IN1 = 4, IN2 = 5;             // left motor  (MOTOR-A)
const int IN3 = 6, IN4 = 7;             // right motor (MOTOR-B)

// Premium parts
const int OLED_SDA = 10, OLED_SCL = 8;
const int I2S_BCLK = 0, I2S_LRC = 1, I2S_DIN = 3;
const int VOLUME = 80;                  // loudness in percent, 0..100

const int PWM_MAX = 255;                // full 5 V from the step-up module
const unsigned long FAILSAFE_MS = 500;  // stop if no command arrives
const bool LOW_TX_POWER = false;        // set true if phones cannot join a C3 Super Mini

// Written by the web flasher at the start of the "spiffs" partition.
struct RobotConfig {
  char magic[8];    // "RBTCFG3"
  char name[33];    // Wi-Fi name: letters, digits and "-"
  char pin[65];     // Wi-Fi password, 8 characters or more
  uint8_t premium;  // 1 = face and speaker
};

struct VoiceRequest {
  uint8_t language;  // 0 = Indonesian, 1 = English
  uint8_t phrase;
};

WebServer server(80);
DNSServer dns;
I2SClass i2s;
RobotConfig robot;
bool saved = false;      // the settings came from the web flasher
bool premium = false;
bool screenOk = false;
bool wifiOk = false;
unsigned long lastCommand = 0;
unsigned long lastReport = 0;

// face
uint8_t mood = FACE_HAPPY;
unsigned long moodSince = 0;
int8_t lookX = 0, lookY = 0;

// voice
QueueHandle_t voiceQueue = nullptr;
volatile bool talking = false;
volatile int loudness = 0;   // of the sound being played, 0..32767

// v: -255..255 (positive = forward)
void motor(int pinA, int pinB, int v) {
  analogWrite(pinA, v > 0 ? v : 0);
  analogWrite(pinB, v < 0 ? -v : 0);
}

void drive(int left, int right) {
  motor(IN1, IN2, left);
  motor(IN3, IN4, right);
}

void setMood(uint8_t next) {
  mood = next;
  moodSince = millis();
}

// Draws the face again only when something on it changes.
void updateFace() {
  static FaceState shown = {255, 0, 0, 0, 0};
  static unsigned long lastFrame = 0, blinkStart = 0, blinkGap = 2500;
  unsigned long now = millis();
  if (!screenOk || now - lastFrame < 70) return;

  // love and wow fade back to happy; sleep stays until something happens
  if ((mood == FACE_LOVE || mood == FACE_WOW) && now - moodSince > 4000) mood = FACE_HAPPY;
  if (now - blinkStart > blinkGap) {
    blinkStart = now;
    blinkGap = 2000 + random(3000);
  }

  FaceState next;
  next.mood = mood;
  next.lookX = lookX;
  next.lookY = lookY;
  next.blink = now - blinkStart < 150;
  next.mouth = talking ? constrain(1 + loudness / 4000, 1, 4) : 0;
  if (memcmp(&next, &shown, sizeof(next)) == 0) return;

  shown = next;
  lastFrame = now;
  faceDraw(next);
  faceSend();
}

// Plays sentences in the background, so driving keeps working while it talks.
void voiceTask(void *) {
  // the step tables of IMA ADPCM, the format used in voice.h
  static const int16_t STEPS[89] = {
      7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
      73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
      449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
      2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
      9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
  static const int8_t INDEX_CHANGE[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  static int16_t sound[2 * 256];   // left and right get the same sample

  VoiceRequest request;
  for (;;) {
    xQueueReceive(voiceQueue, &request, portMAX_DELAY);
    const VoiceClip &clip = VOICE[request.language][request.phrase];
    int value = 0, index = 0;
    uint32_t position = 0;
    talking = true;

    // a new request cuts off the old sentence
    while (position < clip.samples && uxQueueMessagesWaiting(voiceQueue) == 0) {
      int count = 0, peak = 0;
      for (; count < 256 && position < clip.samples; count++, position++) {
        int nibble = (clip.data[position / 2] >> (position % 2 * 4)) & 15;
        int step = STEPS[index];
        int diff = step >> 3;
        if (nibble & 4) diff += step;
        if (nibble & 2) diff += step >> 1;
        if (nibble & 1) diff += step >> 2;
        value = constrain(value + (nibble & 8 ? -diff : diff), -32768, 32767);
        index = constrain(index + INDEX_CHANGE[nibble & 7], 0, 88);
        int16_t sample = value * VOLUME / 100;
        sound[2 * count] = sample;
        sound[2 * count + 1] = sample;
        peak = max(peak, abs((int)sample));
      }
      loudness = peak;
      i2s.write((const uint8_t *)sound, count * 4);
    }

    // some silence, so the speaker does not hum or repeat the last bit
    memset(sound, 0, sizeof(sound));
    for (int i = 0; i < 8; i++) i2s.write((const uint8_t *)sound, sizeof(sound));
    talking = false;
  }
}

bool voiceBegin() {
  i2s.setPins(I2S_BCLK, I2S_LRC, I2S_DIN);
  if (!i2s.begin(I2S_MODE_STD, VOICE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;
  voiceQueue = xQueueCreate(1, sizeof(VoiceRequest));
  return voiceQueue && xTaskCreate(voiceTask, "voice", 4096, nullptr, 2, nullptr) == pdPASS;
}

void say(int phrase, int language) {
  if (!voiceQueue || phrase < 0 || phrase >= VOICE_PHRASES) return;
  VoiceRequest request = {(uint8_t)language, (uint8_t)phrase};
  xQueueOverwrite(voiceQueue, &request);
  // "thank you" shows hearts, "hooray" looks surprised
  setMood(phrase == 2 ? FACE_LOVE : phrase == 3 ? FACE_WOW : FACE_HAPPY);
}

// The header lets the setup web app (a different address) read the answer.
void reply() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(204);
}

void handleCommand() {
  char dir = server.arg("d").charAt(0);
  int percent = constrain(server.arg("s").toInt(), 0, 100);
  int v = PWM_MAX * percent / 100;
  lastCommand = millis();

  // The eyes look where the robot goes. The face looks at you, so the
  // robot's left is on the right side of the screen.
  int x = 0, y = 0;
  switch (dir) {
    case 'F': drive(v, v);   y = -1; break;
    case 'B': drive(-v, -v); y = 1;  break;
    case 'L': drive(-v, v);  x = 1;  break;
    case 'R': drive(v, -v);  x = -1; break;
    default:  drive(0, 0);
  }
  lookX = x;
  lookY = y;
  if (x || y) mood = FACE_HAPPY;   // driving wakes it up
  reply();
}

void handleSay() {
  say(server.arg("n").toInt(), server.arg("l") == "en" ? 1 : 0);
  reply();
}

void handleFace() {
  String f = server.arg("f");
  setMood(f == "love" ? FACE_LOVE : f == "wow" ? FACE_WOW : f == "sleep" ? FACE_SLEEP : FACE_HAPPY);
  reply();
}

void showPage() {
  String page = PAGE;
  page.replace("%NAME%", robot.name);
  page.replace("%MODEL%", premium ? "premium" : "basic");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html", page);
}

// Phones test for internet by asking for a known web page. Sending them to the
// robot instead is what makes the control page pop up after joining.
void openPage() {
  server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
  server.send(302, "text/plain", "");
}

bool validName(const char *name) {
  if (name[0] == 0) return false;
  for (; *name; name++) {
    if (!isalnum((unsigned char)*name) && *name != '-') return false;
  }
  return true;
}

bool loadConfig(RobotConfig &cfg) {
  const esp_partition_t *part = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (!part || esp_partition_read(part, 0, &cfg, sizeof(cfg)) != ESP_OK) return false;
  cfg.name[32] = 0;
  cfg.pin[64] = 0;
  size_t pinLength = strlen(cfg.pin);
  return memcmp(cfg.magic, "RBTCFG3", 8) == 0 && validName(cfg.name) &&
         pinLength >= 8 && pinLength <= 63;
}

// Many robots in one room share the air better on different channels.
int channelFor(const char *name) {
  unsigned sum = 0;
  while (*name) sum += *name++;
  const int channels[] = {1, 6, 11};
  return channels[sum % 3];
}

// The web flasher reads this line to check that the robot is ready.
void report() {
  if (!wifiOk) {
    Serial.println("Wi-Fi did not start. Press RESET.");
    return;
  }
  Serial.printf("ROBOT_READY=%s IP=%s CONFIG=%s MODEL=%s SCREEN=%s\n", robot.name,
                WiFi.softAPIP().toString().c_str(), saved ? "SAVED" : "DEFAULT",
                premium ? "PREMIUM" : "BASIC", !premium ? "NONE" : screenOk ? "OK" : "MISSING");
}

void setup() {
  drive(0, 0);
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);   // never block when no computer is attached
#endif
  delay(1500);
  Serial.println("CocoRover firmware (RBTCFG3)");

  saved = loadConfig(robot);
  if (!saved) {
    strcpy(robot.name, DEFAULT_NAME);
    strcpy(robot.pin, DEFAULT_PIN);
  }

  premium = saved && robot.premium == 1;
  if (premium || !saved) screenOk = faceBegin(OLED_SDA, OLED_SCL);
  if (!saved) premium = screenOk;   // no settings yet: a screen means Premium

  WiFi.mode(WIFI_AP);
  // visible network (0), only one phone at a time (1)
  wifiOk = WiFi.softAP(robot.name, robot.pin, channelFor(robot.name), 0, 1);
  if (LOW_TX_POWER) WiFi.setTxPower(WIFI_POWER_8_5dBm);

  dns.start(53, "*", WiFi.softAPIP());   // every web name leads to the robot
  if (MDNS.begin("cocorover")) MDNS.addService("http", "tcp", 80);

  server.on("/", showPage);
  server.on("/c", handleCommand);
  server.on("/say", handleSay);
  server.on("/face", handleFace);
  server.on("/ping", reply);             // connection check, does not touch the motors
  server.onNotFound(openPage);
  server.begin();

  if (premium && voiceBegin()) say(0, 0);   // "Halo! Aku CocoRover."
}

void loop() {
  server.handleClient();
  if (millis() - lastCommand > FAILSAFE_MS) {
    drive(0, 0);
    lookX = lookY = 0;
  }
  updateFace();
  if (millis() - lastReport > 3000) {
    lastReport = millis();
    report();
  }
  delay(2);
}
