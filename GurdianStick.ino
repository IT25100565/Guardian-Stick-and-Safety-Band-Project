// ====== Blynk ======
#define BLYNK_TEMPLATE_ID "TMPL66O2MG39j"
#define BLYNK_TEMPLATE_NAME "Gurdian Stick"
#define BLYNK_AUTH_TOKEN    "sp7idSnMfTSrUufcF_2vNso0M11K0dU7"

// GuardianStick.ino

#include <WiFi.h>
#include <esp_now.h>
#include <BlynkSimpleEsp32.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_ADXL345_U.h>

char ssid[] = "HTTP";
char pass[] = "$kumara$";

// ====== Pins ======
const int PIN_LED_TORCH = 15;
const int PIN_BTN_TORCH = 4;   // INPUT_PULLUP -> pressed = LOW
const int PIN_BTN_OFF   = 13;   // INPUT_PULLUP

// ====== ADXL345 ======
Adafruit_ADXL345_Unified accel = Adafruit_ADXL345_Unified(12345);

// ====== ESPNOW ======
typedef enum : uint8_t { MSG_HEARTBEAT=1, MSG_FALL_ALERT=2, MSG_FALL_CLEAR=3 } MsgType;
typedef struct __attribute__((packed)) {
  uint8_t type;
  uint32_t seq;
  uint32_t ts_ms;
} ESPNOWMsg;

uint8_t BAND_PEER_MAC[6] = {0x88, 0x57, 0x21, 0x2F, 0x44, 0x1C}; // Safety Band MAC
esp_now_peer_info_t peerInfo = {};

volatile uint32_t txSeq = 0;
unsigned long lastHB = 0;
const unsigned long HB_INTERVAL = 1000;

// ====== Fall detection ======
bool fallActive = false;
unsigned long fallStartMs = 0;

// Thresholds (tune in field)
const float THRESH_FREEFALL_G = 0.30;    // ~0.3g freefall
const int   FREEFALL_TIME_MS  = 250;
const float IMPACT_G          = 2.0;     // impact threshold
const int   IMPACT_WINDOW_MS  = 800;

unsigned long freefallStart = 0;
bool inFreefall = false;

// ====== Buttons ======
bool torchOn = false;
unsigned long btnTorchDown = 0;
unsigned long btnOffDown = 0;
const unsigned long LONGPRESS_MS = 1800;

// ====== Utils ======
void sendNow(MsgType t) {
  ESPNOWMsg m;
  m.type = t;
  m.seq = ++txSeq;
  m.ts_ms = millis();
  esp_now_send(BAND_PEER_MAC, (uint8_t*)&m, sizeof(m));

  // Debug
  Serial.print("ESPNOW Sent: type=");
  Serial.print(t);
  Serial.print(" seq=");
  Serial.println(m.seq);
}

void onESPSend(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
  Serial.print("ESPNOW Status: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "Success" : "Fail");
}

// ====== Blynk ======
BlynkTimer timer;
void blynkPushStates() {
  Blynk.virtualWrite(V1, fallActive ? 1 : 0);
  Blynk.virtualWrite(V2, torchOn ? 1 : 0);
}

void setupWiFiAndNow() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  while (WiFi.status() != WL_CONNECTED) delay(200);

  int ch = WiFi.channel(); // lock ESP-NOW to router channel

  if (esp_now_init() != ESP_OK) { delay(200); esp_now_init(); }
  esp_now_register_send_cb(onESPSend);

  memcpy(peerInfo.peer_addr, BAND_PEER_MAC, 6);
  peerInfo.channel = ch;
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
}

void setup() {
  Serial.begin(115200);

  pinMode(PIN_LED_TORCH, OUTPUT);
  pinMode(PIN_BTN_TORCH, INPUT_PULLUP);
  pinMode(PIN_BTN_OFF,   INPUT_PULLUP);

  if(!accel.begin()) {
    Serial.println("ADXL345 not detected");
    while(1) delay(100);
  }
  accel.setRange(ADXL345_RANGE_16_G);
  accel.setDataRate(ADXL345_DATARATE_100_HZ);

  setupWiFiAndNow();

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  timer.setInterval(1000, blynkPushStates);

  Serial.println("Guardian Stick Ready...");
}

void loopButtons() {
  // Torch toggle on release
  bool tPressed = (digitalRead(PIN_BTN_TORCH) == LOW);
  static bool tPrev = false;
  if (tPressed && !tPrev) btnTorchDown = millis();
  if (!tPressed && tPrev && (millis() - btnTorchDown > 50)) {
    torchOn = !torchOn;
    digitalWrite(PIN_LED_TORCH, torchOn ? HIGH : LOW);
    Serial.print("Torch toggled: ");
    Serial.println(torchOn ? "ON" : "OFF");
  }
  tPrev = tPressed;

  // Off/silence long press
  bool oPressed = (digitalRead(PIN_BTN_OFF) == LOW);
  static bool oPrev = false;
  if (oPressed && !oPrev) btnOffDown = millis();
  if (oPressed && (millis() - btnOffDown > LONGPRESS_MS)) {
    if (fallActive) {
      fallActive = false;
      sendNow(MSG_FALL_CLEAR);
      Blynk.virtualWrite(V1, 0);
      Serial.println("Fall alert cleared (long press).");
    }
  }
  oPrev = oPressed;
}

void loopHeartBeat() {
  if (millis() - lastHB >= HB_INTERVAL) {
    lastHB = millis();
    sendNow(MSG_HEARTBEAT);
    Serial.println("Heartbeat sent.");
  }
}

void loopAccelFallDetect() {
  sensors_event_t event;
  accel.getEvent(&event);

  float ax = event.acceleration.x / 9.80665;
  float ay = event.acceleration.y / 9.80665;
  float az = event.acceleration.z / 9.80665;
  float g = sqrt(ax*ax + ay*ay + az*az);

  unsigned long now = millis();

  // Debug raw readings
  Serial.print("[");
  Serial.print(now);
  Serial.print(" ms] Accel (g): ");
  Serial.print(ax, 2); Serial.print(", ");
  Serial.print(ay, 2); Serial.print(", ");
  Serial.print(az, 2); Serial.print(" | Total g=");
  Serial.println(g, 2);

  if (g < THRESH_FREEFALL_G) {
    if (!inFreefall) { 
      inFreefall = true; 
      freefallStart = now; 
      Serial.println("Freefall detected (start).");
    }
  } else {
    if (inFreefall && (now - freefallStart >= FREEFALL_TIME_MS)) {
      if (g >= IMPACT_G) {
        if (!fallActive) {
          fallActive = true;
          fallStartMs = now;
          sendNow(MSG_FALL_ALERT);
          Blynk.virtualWrite(V1, 1);
          Serial.println("FALL ALERT TRIGGERED!");
        }
      }
    }
    if (inFreefall) {
      Serial.println("Freefall ended.");
    }
    inFreefall = false;
  }

  // Slow down debug output
  delay(200);  // 200 ms = 5 Hz printing
}

void loop() {
  Blynk.run();
  timer.run();

  loopButtons();
  loopHeartBeat();
  loopAccelFallDetect();
}