/***************************************************
   Guardian Project - Band ESP32 Code
   Features:
   1. Reads heart rate and SpO2 from MAX30102 oximeter
   2. Sends data to Blynk app
   3. Vibration alert for medication reminder
   4. Vibration pattern: three short, three long, three short
***************************************************/

/*************** BLYNK CREDENTIALS ***************/
#define BLYNK_TEMPLATE_ID   "TMPL6ze5ushT8"           // Match with Blynk Template
#define BLYNK_TEMPLATE_NAME "Guardian Stick and Band"
#define BLYNK_AUTH_TOKEN    "5ezUg1J4CzhWVIK8_8n8l0gzm9D1cKnS" // Band's unique Auth Token

/*************** LIBRARIES ***************/
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include "MAX30105.h"         // SparkFun MAX3010x library
#include "heartRate.h"        // For heart rate calculation
#include <ArduinoJson.h>
#include <TimeLib.h>
#include <time.h>              // Needed for NTP

/*************** WI-FI DETAILS ***************/
char ssid[] = "Pixel 5";       // Your Wi-Fi SSID
char pass[] = "12345678";      // Your Wi-Fi Password

/*************** BLYNK TIMER ***************/
BlynkTimer timer;

/*************** HARDWARE PINS ***************/
#define VIBRATOR_PIN  18    // Vibration motor pin

/*************** VIRTUAL PINS ***************/
#define V_HEART_RATE  V10   // Heart rate data to Blynk
#define V_SPO2        V11   // SpO2 data to Blynk
#define V_MEDICATION  V15   // Medication reminder trigger

/*************** MAX30102 OXIMETER ***************/
MAX30105 particleSensor;

/*************** GLOBAL VARIABLES ***************/
long medicationStart = -1;       // Start time in seconds from midnight (-1 means not set)
long medicationEnd = -1;         // End time in seconds from midnight (optional)
bool hasTriggeredToday = false;  // Track if reminder triggered today
unsigned long lastDebugPrint = 0;
int lastDay = 0;

/*************** TIME CONFIGURATION ***************/
const long gmtOffset_sec = 19800; // GMT +5:30 (Sri Lanka)
const int daylightOffset_sec = 0; // No daylight saving
const char* ntpServer1 = "pool.ntp.org";
const char* ntpServer2 = "time.nist.gov";
const char* ntpServer3 = "time.google.com";

/***************************************************
   SETUP OXIMETER
***************************************************/
void setupOximeter() {
  if (!particleSensor.begin(Wire, I2C_SPEED_STANDARD)) {
    Serial.println("❌ MAX30102 not found. Check wiring!");
    while (1);
  }
  Serial.println("✅ MAX30102 Initialized.");

  // Configure MAX30102
  particleSensor.setup();
  particleSensor.setPulseAmplitudeRed(0x0A);   // Red LED low power
  particleSensor.setPulseAmplitudeGreen(0);    // Green LED off
}

/***************************************************
   SEND HEART RATE DATA
***************************************************/
void sendOximeterData() {
  long irValue = particleSensor.getIR();

  if (checkForBeat(irValue) == true) {
    static int beatsPerMinute;
    static int beatAvg;
    static int beatCount = 0;
    static long lastBeat = 0;

    long delta = millis() - lastBeat;
    lastBeat = millis();

    beatsPerMinute = 60 / (delta / 1000.0);

    // Average BPM
    beatCount++;
    static int totalBeats = 0;
    totalBeats += beatsPerMinute;
    beatAvg = totalBeats / beatCount;

    // Send to Blynk
    Blynk.virtualWrite(V_HEART_RATE, beatAvg);
    Serial.print("❤️ Heart Rate: ");
    Serial.print(beatAvg);
    Serial.println(" BPM");
  }

  // Placeholder SpO2 value
  int spo2 = 98;
  Blynk.virtualWrite(V_SPO2, spo2);
}

/***************************************************
   VIBRATION PATTERN: Three short, three long, three short
***************************************************/
void playMedicationPattern() {
  // Three short
  for (int i = 0; i < 3; i++) {
    digitalWrite(VIBRATOR_PIN, HIGH);
    delay(200);
    digitalWrite(VIBRATOR_PIN, LOW);
    delay(200);
  }

  delay(300); // Pause before long pulses

  // Three long
  for (int i = 0; i < 3; i++) {
    digitalWrite(VIBRATOR_PIN, HIGH);
    delay(600);
    digitalWrite(VIBRATOR_PIN, LOW);
    delay(300);
  }

  delay(300); // Pause before final short pulses

  // Three short
  for (int i = 0; i < 3; i++) {
    digitalWrite(VIBRATOR_PIN, HIGH);
    delay(200);
    digitalWrite(VIBRATOR_PIN, LOW);
    delay(200);
  }
}

/***************************************************
   RECEIVE MEDICATION TIMES FROM BLYNK
***************************************************/
BLYNK_WRITE(V_MEDICATION) {
  medicationStart = param[0].asLong();
  medicationEnd = param[1].asLong();

  Serial.print("Medication Start Time: ");
  Serial.println(medicationStart);
  if (medicationEnd > 0) {
    Serial.print("Medication End Time: ");
    Serial.println(medicationEnd);
  } else {
    Serial.println("No end time set (single time mode).");
  }

  hasTriggeredToday = false;
  Serial.println("🔄 Trigger flag reset for new medication time.");
}

/***************************************************
   CHECK AND TRIGGER MEDICATION REMINDER
***************************************************/
void checkMedicationReminder() {
  if (medicationStart == -1) return;

  time_t currentTime = now();
  long currentSeconds = hour(currentTime) * 3600L +
                        minute(currentTime) * 60L +
                        second(currentTime);
  static long lastSeconds = 0;
  int currentDay = day(currentTime);

  // Print debug every 10 sec
  if (millis() - lastDebugPrint > 10000) {
    Serial.printf("🕐 Debug - Time: %02d:%02d:%02d | Start: %ld | End: %ld | Triggered: %s | Day: %d\n",
                  hour(currentTime), minute(currentTime), second(currentTime),
                  medicationStart, medicationEnd,
                  hasTriggeredToday ? "true" : "false", currentDay);
    lastDebugPrint = millis();
  }

  // Reset trigger if day changes
  if (currentDay != lastDay) {
    hasTriggeredToday = false;
    lastDay = currentDay;
    Serial.println("🌅 New day detected - Reset trigger flag.");
  }

  // Trigger condition
  bool crossCondition = (lastSeconds < medicationStart && currentSeconds >= medicationStart);
  bool withinWindow = (medicationEnd <= 0 || currentSeconds < medicationEnd);
  bool shouldTrigger = crossCondition && withinWindow && !hasTriggeredToday;

  bool missedTrigger = (currentSeconds >= medicationStart &&
                        currentSeconds < medicationStart + 60 &&
                        lastSeconds == 0 &&
                        !hasTriggeredToday);

  if (shouldTrigger || missedTrigger) {
    Serial.println("💊 Medication time reached! Playing vibration pattern...");
    playMedicationPattern();
    Serial.println("✅ Vibration sequence completed.");
    hasTriggeredToday = true;
  }

  lastSeconds = currentSeconds;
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
   SYNC TIME WITH NTP
***************************************************/
void syncTimeWithNTP() {
  Serial.println("Syncing time with NTP...");
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer1, ntpServer2, ntpServer3);

  struct tm timeinfo;
  int ntpAttempt = 0;

  while (!getLocalTime(&timeinfo) && ntpAttempt < 10) {
    Serial.print(".");
    delay(1000);
    ntpAttempt++;
  }

  if (!getLocalTime(&timeinfo)) {
    Serial.println("\n⚠️ Failed to obtain time from NTP!");
  } else {
    Serial.println("\n✅ Time sync successful!");
    Serial.print("Local Time: ");
    Serial.println(&timeinfo, "%A, %B %d %Y %H:%M:%S");

    time_t utcTime = mktime(&timeinfo);
    setTime(utcTime + gmtOffset_sec);  // Apply Sri Lanka offset
    Serial.println("✅ TimeLib updated with local time.");
  }
}

/***************************************************
   SETUP
***************************************************/
void setup() {
  Serial.begin(115200);
  Wire.begin();

  pinMode(VIBRATOR_PIN, OUTPUT);
  digitalWrite(VIBRATOR_PIN, LOW);

  Serial.println("\n--- Guardian Band Booting ---");

  // Connect to Wi-Fi
  Serial.println("Connecting to Wi-Fi...");
  WiFi.begin(ssid, pass);
  int wifiAttempt = 0;
  while (WiFi.status() != WL_CONNECTED && wifiAttempt < 30) {
    delay(500);
    Serial.print(".");
    wifiAttempt++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ Wi-Fi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n❌ Wi-Fi Connection Failed!");
    return;
  }

  // Sync Time
  syncTimeWithNTP();

  // Connect to Blynk
  Serial.println("Connecting to Blynk...");
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  Serial.println("✅ Blynk Connected!");

  // Initialize Oximeter
  setupOximeter();

  // Timers
  timer.setInterval(1000L, sendOximeterData);
  timer.setInterval(1000L, checkMedicationReminder);
  timer.setInterval(5000L, checkBlynkConnection);

  Serial.println("Band setup complete. Waiting for data...");
}

/***************************************************
   LOOP
***************************************************/
void loop() {
  Blynk.run();
  timer.run();
}
