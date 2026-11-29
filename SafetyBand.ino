// ====== Blynk ======
#define BLYNK_TEMPLATE_ID "TMPL6gqReaz1L"
#define BLYNK_TEMPLATE_NAME "Safety Band"
#define BLYNK_AUTH_TOKEN    "vEsxaetczdqaiUGoY2i55qnFqA91TVrW"

// SafetyBand.ino

#include <WiFi.h>
#include <esp_now.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include "MAX30100_PulseOximeter.h"

char ssid[] = "HTTP";
char pass[] = "$kumara$";

// ====== Pins ======
const int PIN_BUZZER = 15;
const int PIN_MOTOR  = 18;
const int PIN_BTN_OFF = 27;

// ====== MAX30100 ======
PulseOximeter pox;
uint32_t lastSpo2Push = 0;

// ====== ESPNOW ======
typedef enum : uint8_t { MSG_HEARTBEAT=1, MSG_FALL_ALERT=2, MSG_FALL_CLEAR=3 } MsgType;
typedef struct __attribute__((packed)) {
  uint8_t type;
  uint32_t seq;
  uint32_t ts_ms;
} ESPNOWMsg;

uint8_t STICK_PEER_MAC[6] = {0x80, 0xF3, 0xDA, 0x53, 0x6C, 0x60}; // Guardian Stick MAC
esp_now_peer_info_t peerInfo = {};

volatile uint32_t lastHBMillis = 0;
const uint32_t OUT_OF_RANGE_MS = 8000;
bool outOfRange = false;

// ====== Alerts ======
bool fallAlertActive = false;
uint32_t fallAlertStart = 0;

bool medAlertActive = false;
uint32_t medAlertStart = 0;

const uint32_t FALL_MIN_MS = 120000; // 2min

// ====== Buttons ======
uint32_t btnDown = 0;
const uint32_t LONGPRESS_MS = 1800;

// ====== Blynk ======
BlynkTimer timer;
void blynkPushStates() {
  Blynk.virtualWrite(V6, outOfRange ? 1 : 0);
  Blynk.virtualWrite(V1, fallAlertActive ? 1 : 0);
}

// Medication trigger from app
BLYNK_WRITE(V5) {
  int v = param.asInt();
  if (v == 1) {
    medAlertActive = true;
    medAlertStart = millis();
    Blynk.virtualWrite(V5, 0); // ack/reset
  }
}

// ====== PWM helpers ======
void setBuzzer(bool on) { ledcWrite(PIN_BUZZER, on ? 200 : 0); }
void setMotor(bool on)  { ledcWrite(PIN_MOTOR, on ? 255 : 0); }

void patternFall() {
  // Buzzer: 700ms ON, 300ms OFF; Motor: 500ms ON, 500ms OFF
  uint32_t t = millis() - fallAlertStart;
  setBuzzer((t % 1000) < 700);
  setMotor((t % 1000) < 500);
}

void patternMedication() {
  // Three 150ms pulses then 1.5s pause
  uint32_t t = millis() - medAlertStart;
  uint32_t cycle = t % 1950;
  bool on = (cycle < 150) || (cycle >= 300 && cycle < 450) || (cycle >= 600 && cycle < 750);
  setBuzzer(on);
  setMotor(on);
}

void patternOutOfRange() {
  uint32_t cycle = millis() % 2500;
  bool on = (cycle < 200);
  setBuzzer(on);
  setMotor(on);
}

void stopAllActuators() {
  setBuzzer(false);
  setMotor(false);
}

// ====== ESPNOW callbacks ======
#include <esp_wifi.h>  // For wifi_tx_info_t
void onESPSend(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {}

// Updated receive callback for ESP32 core 3.x+
void onESPReceive(const esp_now_recv_info_t *esp_now_info, const uint8_t *data, int data_len) {
  if (data_len != sizeof(ESPNOWMsg)) return;
  ESPNOWMsg m;
  memcpy(&m, data, sizeof(m));
  if (m.type == MSG_HEARTBEAT) {
    lastHBMillis = millis();
  } else if (m.type == MSG_FALL_ALERT) {
    fallAlertActive = true;
    fallAlertStart = millis();
    Blynk.virtualWrite(V1, 1);
    // Optional: Blynk.logEvent("fall_emergency", "Fall detected");
  } else if (m.type == MSG_FALL_CLEAR) {
    fallAlertActive = false;
    stopAllActuators();
    Blynk.virtualWrite(V1, 0);
  }
}

// ====== WiFi + ESP-NOW ======
void setupWiFiAndNow() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) delay(200);

  int ch = WiFi.channel();

  if (esp_now_init() != ESP_OK) { delay(200); esp_now_init(); }
  esp_now_register_send_cb(onESPSend);
  esp_now_register_recv_cb(onESPReceive);

  memcpy(peerInfo.peer_addr, STICK_PEER_MAC, 6);
  peerInfo.channel = ch;
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
}

// ====== MAX30100 ======
void onBeatDetected() {}

void setup() {
  Serial.begin(115200);

  pinMode(PIN_BTN_OFF, INPUT_PULLUP);
  
  // Correct PWM setup for buzzer and motor
  ledcAttach(PIN_BUZZER, 2000, 10);
  ledcAttach(PIN_MOTOR, 1000, 8);
  
  stopAllActuators();

  setupWiFiAndNow();
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  timer.setInterval(1000, blynkPushStates);

  if (!pox.begin()) {
    Serial.println("MAX30100 init failed");
  } else {
    pox.setIRLedCurrent(MAX30100_LED_CURR_27_1MA);
    pox.setOnBeatDetectedCallback(onBeatDetected);
  }
}

void loopButtons() {
  bool pressed = (digitalRead(PIN_BTN_OFF) == LOW);
  static bool prev = false;
  static uint32_t downAt = 0;
  if (pressed && !prev) downAt = millis();
  if (pressed && (millis() - downAt > LONGPRESS_MS)) {
    fallAlertActive = false;
    medAlertActive = false;
    stopAllActuators();
    Blynk.virtualWrite(V1, 0);
    // Optional: esp_deep_sleep_start();
  }
  prev = pressed;
}

void loopOutOfRange() {
  bool was = outOfRange;
  outOfRange = (millis() - lastHBMillis > OUT_OF_RANGE_MS);
  if (outOfRange != was) Blynk.virtualWrite(V6, outOfRange ? 1 : 0);
}

void loopSpO2() {
  pox.update();
  if (millis() - lastSpo2Push >= 1000) {
    lastSpo2Push = millis();
    float spo2 = pox.getSpO2();
    float hr = pox.getHeartRate();
    if (!isnan(spo2) && spo2 > 0) Blynk.virtualWrite(V3, (int)spo2);
    if (!isnan(hr) && hr > 0)     Blynk.virtualWrite(V4, (int)hr);
  }
}

void loopAlerts() {
  if (fallAlertActive) { patternFall(); return; }
  if (medAlertActive)  { patternMedication();
    if (millis() - medAlertStart > 30000) { medAlertActive = false; stopAllActuators(); }
    return;
  }
  if (outOfRange) { patternOutOfRange(); return; }
  stopAllActuators();
}

void loop() {
  Blynk.run();
  timer.run();
  loopButtons();
  loopOutOfRange();
  loopSpO2();
  loopAlerts();
}