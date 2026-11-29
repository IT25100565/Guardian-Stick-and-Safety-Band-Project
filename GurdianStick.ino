/***************************************************
   Guardian Project - Stick ESP32 Code
***************************************************/

/*************** BLYNK CREDENTIALS ***************/
#define BLYNK_TEMPLATE_ID   "TMPL6ze5ushT8"
#define BLYNK_TEMPLATE_NAME "Guardian Stick and Band"
#define BLYNK_AUTH_TOKEN    "geW4ypCcPNpJWetpDmJGGyVXcAgLikVY"

/*************** LIBRARIES ***************/
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Adafruit_ADXL345_U.h>

/*************** WI-FI DETAILS ***************/
char ssid[] = "Pixel 5";       
char pass[] = "12345678";     

/*************** BLYNK TIMER ***************/
BlynkTimer timer;

/*************** HARDWARE PINS ***************/
#define LED_PIN        15
#define BUTTON_PIN      4
#define EMERGENCY_PIN  13
#define BUZZER_PIN     14

/*************** VIRTUAL PINS ***************/
#define V_FALL_ALERT      V14
#define V_TORCH           V16
#define V_EMERGENCY_TEXT  V17
#define V_SOS             V13

/*************** ADXL345 SENSOR ***************/
Adafruit_ADXL345_Unified accel = Adafruit_ADXL345_Unified(123);

/*************** SETTINGS ***************/
const float FALL_THRESHOLD = 15.0;

bool torchState = false;
bool lastButtonState = HIGH;
unsigned long lastDebounceTime = 0;
const unsigned long debounceDelay = 50;

// Fall detection
bool fallBuzzerActive = false;
unsigned long fallStartTime = 0;
const unsigned long ALERT_DURATION = 5000; // 5 sec

// SOS manual control
bool sosActive = false;

// Emergency button
bool lastEmergencyState = HIGH;
unsigned long lastEmergencyDebounceTime = 0;
bool emergencyActive = false;
unsigned long emergencyStartTime = 0;
const unsigned long EMERGENCY_DURATION = 5000;


void updateBuzzer() {
  // If either SOS or Fall detection is active, buzzer stays ON
  bool buzzerOn = (sosActive || fallBuzzerActive);
  
  // For active-low buzzer: LOW = on, HIGH = off
  digitalWrite(BUZZER_PIN, buzzerOn ? LOW : HIGH);
  
  // Sync Blynk SOS button state with buzzer state (ON = 1 when buzzer on, OFF = 0 when off)
  if (Blynk.connected()) {
    Blynk.virtualWrite(V_SOS, buzzerOn ? 1 : 0);
  }
  
  // Debug pin state
  int pinState = digitalRead(BUZZER_PIN);
  static unsigned long lastBuzzerDebug = 0;
  if (millis() - lastBuzzerDebug > 1000) {
    Serial.print("Buzzer state: ");
    Serial.print(buzzerOn ? "ON" : "OFF");
    Serial.print(" (Pin: ");
    Serial.print(pinState == LOW ? "LOW" : "HIGH");
    Serial.print(", SOS: ");
    Serial.print(sosActive ? "1" : "0");
    Serial.print(", Fall: ");
    Serial.print(fallBuzzerActive ? "1" : "0");
    Serial.println(")");
    lastBuzzerDebug = millis();
  }
}


/***************************************************
   FALL DETECTION
***************************************************/
void checkFall() {
  sensors_event_t event;
  accel.getEvent(&event);

  float totalAccel = sqrt(
    event.acceleration.x * event.acceleration.x +
    event.acceleration.y * event.acceleration.y +
    event.acceleration.z * event.acceleration.z
  );

  if (totalAccel > FALL_THRESHOLD && !fallBuzzerActive) {
    Serial.print("⚠️ Fall detected! Accel: ");
    Serial.println(totalAccel);

    fallBuzzerActive = true;      // Activate fall buzzer
    fallStartTime = millis();

    if (Blynk.connected()) {
      Blynk.virtualWrite(V_FALL_ALERT, 1);
    }
    
    updateBuzzer(); // Immediately update buzzer and Blynk SOS state
  }
}


/***************************************************
   MANAGE FALL BUZZER
***************************************************/
void manageFallBuzzer() {
  if (fallBuzzerActive && (millis() - fallStartTime >= ALERT_DURATION)) {
    fallBuzzerActive = false;  // End fall buzzer
    
    if (Blynk.connected()) {
      Blynk.virtualWrite(V_FALL_ALERT, 0);
    }
    Serial.println("Fall alert duration ended → Buzzer OFF unless SOS is active");
    
    updateBuzzer(); // Update buzzer and Blynk SOS state
  }
}



/***************************************************
   EMERGENCY BUTTON
***************************************************/
void checkEmergencyButton() {
  int reading = digitalRead(EMERGENCY_PIN);

  if (reading != lastEmergencyState) lastEmergencyDebounceTime = millis();

  if ((millis() - lastEmergencyDebounceTime) > debounceDelay) {
    if (reading == LOW && !emergencyActive) {
      emergencyActive = true;
      emergencyStartTime = millis();
      Serial.println("🚨 Emergency button pressed!");
      if (Blynk.connected()) {
        Blynk.virtualWrite(V_EMERGENCY_TEXT, "⚠️ EMERGENCY!");
      }
    }
  }
  lastEmergencyState = reading;
}

void manageEmergencyText() {
  if (emergencyActive && (millis() - emergencyStartTime >= EMERGENCY_DURATION)) {
    if (Blynk.connected()) Blynk.virtualWrite(V_EMERGENCY_TEXT, "");
    emergencyActive = false;
    Serial.println("Emergency text cleared.");
  }
}

/***************************************************
   TORCH BUTTON
***************************************************/
void checkButton() {
  int reading = digitalRead(BUTTON_PIN);

  if (reading != lastButtonState) lastDebounceTime = millis();

  if ((millis() - lastDebounceTime) > debounceDelay) {
    bool newState = (reading == LOW);
    if (newState != torchState) {
      torchState = newState;
      digitalWrite(LED_PIN, torchState ? HIGH : LOW);
      Blynk.virtualWrite(V_TORCH, torchState);
    }
  }
  lastButtonState = reading;
}

BLYNK_WRITE(V_TORCH) {
  int value = param.asInt();
  torchState = value;
  digitalWrite(LED_PIN, torchState ? HIGH : LOW);
}

/***************************************************
   SOS BUZZER CONTROL
***************************************************/
BLYNK_WRITE(V_SOS) {
  int value = param.asInt();
  sosActive = value;
  Serial.print("SOS from Blynk: ");
  Serial.println(value);
  
  updateBuzzer(); // Immediately update buzzer and sync Blynk state
}

/***************************************************
   CHECK BLYNK CONNECTION
***************************************************/
void checkBlynkConnection() {
  if (!Blynk.connected()) {
    Serial.println("❌ Blynk Disconnected! Reconnecting...");
    Blynk.connect();
  }
}

/***************************************************
   SETUP
***************************************************/
void setup() {
  Serial.begin(115200);
  Wire.begin();

  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(EMERGENCY_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  digitalWrite(BUZZER_PIN, HIGH); // Start with HIGH for active-low buzzer (off)

  Serial.println("\n--- Guardian Stick Booting ---");

  // Test buzzer pin (active-low: LOW = on, HIGH = off)
  Serial.println("🧪 Testing Buzzer on Pin 14 (active-low)...");
  digitalWrite(BUZZER_PIN, LOW);
  delay(200);
  digitalWrite(BUZZER_PIN, HIGH);
  Serial.println("🧪 Buzzer Test Complete.");

  WiFi.begin(ssid, pass);
  int wifiAttempt = 0;
  while (WiFi.status() != WL_CONNECTED && wifiAttempt < 30) {
    delay(500);
    Serial.print(".");
    wifiAttempt++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ Wi-Fi Connected!");
    Serial.print("IP: "); Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n❌ Wi-Fi Failed!");
    return;
  }

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  Serial.println("✅ Blynk Connected!");

  if (!accel.begin()) {
    Serial.println("❌ ADXL345 not detected!");
    while (1);
  }
  accel.setRange(ADXL345_RANGE_16_G);
  Serial.println("✅ ADXL345 Initialized.");

  timer.setInterval(200L, checkFall);
  timer.setInterval(100L, checkButton);
  timer.setInterval(100L, checkEmergencyButton);
  timer.setInterval(100L, manageEmergencyText);
  timer.setInterval(100L, manageFallBuzzer);
  timer.setInterval(5000L, checkBlynkConnection);
}

/***************************************************
   LOOP
***************************************************/
void loop() {
  Blynk.run();
  timer.run();
  updateBuzzer();  // Always keep buzzer state correct
}
