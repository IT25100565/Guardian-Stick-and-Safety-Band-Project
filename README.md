# Guardian Stick & Safety Band (IoT Assistive Ecosystem)

An ESP32-based assistive hardware ecosystem designed for elderly care and mobility support. The project consists of two interconnected devices—the **Guardian Stick** (smart walking cane) and the **Safety Band** (wearable wristband)—that communicate locally via **ESP-NOW** for ultra-low-latency alerts and connect to the **Blynk IoT Cloud** for remote caregiver monitoring.

---

## 🌟 Key Features

### 🦯 Guardian Stick (`GuardianStick.ino`)
* **Automated Fall Detection:** Uses an ADXL345 3-axis accelerometer to detect freefall ($< 0.30g$ for $\ge 250\text{ ms}$) followed by a high-G impact ($\ge 2.0g$).
* **Proximity Heartbeat:** Broadcasts a 1-second heartbeat packet to the Safety Band via ESP-NOW to ensure the user and their walking stick remain within safe proximity.
* **Built-in LED Torch:** Toggleable flashlight for low-light navigation.
* **Emergency Override:** Long-pressing the off button ($1.8\text{ seconds}$) clears active fall alerts across both devices and the cloud.

### ⌚ Safety Band (`SafetyBand.ino`)
* **Biometric Monitoring:** Continuously tracks Heart Rate (BPM) and Blood Oxygen saturation ($\text{SpO}_2\%$) using a MAX30100 pulse oximeter sensor.
* **Multi-Pattern Haptic & Audio Alerts:** Utilizes PWM-controlled buzzer and vibration motor feedback with distinct patterns for different events:
  * **Fall Alert:** Urgent continuous pulsing (Buzzer: $700\text{ ms}$ ON / $300\text{ ms}$ OFF; Motor: $500\text{ ms}$ ON / $500\text{ ms}$ OFF).
  * **Medication Reminder:** Triggered remotely via the Blynk app; executes three $150\text{ ms}$ pulses followed by a $1.5\text{ s}$ pause (auto-cancels after $30\text{ seconds}$).
  * **Out-of-Range Warning:** Triggers if the Guardian Stick's heartbeat is lost for more than $8\text{ seconds}$ ($200\text{ ms}$ pulse every $2.5\text{ seconds}$).
* **Local Alert Dismissal:** Long-pressing the wearable's button ($1.8\text{ seconds}$) silences active fall or medication alerts.

---

## 🛠️ Hardware Requirements & Pinouts

### 1. Guardian Stick
* **Microcontroller:** ESP32 Development Board
* **Sensor:** ADXL345 Triple-Axis Accelerometer (I2C)
* **Actuators/Inputs:** High-brightness LED (Torch), 2x Push Buttons

| Component | ESP32 Pin | Notes |
| :--- | :--- | :--- |
| **LED Torch** | `GPIO 15` | Digital Output |
| **Torch Toggle Button** | `GPIO 4` | `INPUT_PULLUP` (Active LOW) |
| **Clear Alert Button** | `GPIO 13` | `INPUT_PULLUP` (Active LOW, $1.8\text{ s}$ hold) |
| **ADXL345 SDA / SCL** | `GPIO 21 / 22` | Standard ESP32 I2C Pins |

### 2. Safety Band
* **Microcontroller:** ESP32 Development Board
* **Sensor:** MAX30100 Pulse Oximeter & Heart-Rate Sensor (I2C)
* **Actuators/Inputs:** Passive Buzzer, Coin Vibration Motor, 1x Push Button

| Component | ESP32 Pin | Notes |
| :--- | :--- | :--- |
| **Buzzer** | `GPIO 15` | PWM Output ($2000\text{ Hz}$, 10-bit resolution) |
| **Vibration Motor** | `GPIO 18` | PWM Output ($1000\text{ Hz}$, 8-bit resolution) |
| **Dismiss Alert Button** | `GPIO 27` | `INPUT_PULLUP` (Active LOW, $1.8\text{ s}$ hold) |
| **MAX30100 SDA / SCL** | `GPIO 21 / 22` | Standard ESP32 I2C Pins |

---

## 📡 Communication Architecture

### Local Peer-to-Peer (ESP-NOW)
Both devices lock onto the Wi-Fi router's channel during initialization (`WiFi.channel()`) to allow simultaneous Wi-Fi (Blynk) and ESP-NOW operation. Data is transmitted using a packed struct (`ESPNOWMsg`) containing a message type, sequence number, and timestamp:
* `MSG_HEARTBEAT (1)`: Stick $\rightarrow$ Band (every $1000\text{ ms}$)
* `MSG_FALL_ALERT (2)`: Stick $\rightarrow$ Band (on impact detection)
* `MSG_FALL_CLEAR (3)`: Stick $\rightarrow$ Band (on stick button long-press)

### Cloud Telemetry (Blynk Virtual Pins)

#### Safety Band Datastreams
* `V1`: Fall Alert Status (`0` = Clear, `1` = Active)
* `V3`: Blood Oxygen ($\text{SpO}_2\%$)
* `V4`: Heart Rate (BPM)
* `V5`: Medication Reminder Trigger (App Button $\rightarrow$ Band)
* `V6`: Stick Out-of-Range Status (`0` = In Range, `1` = Out of Range)

#### Guardian Stick Datastreams
* `V1`: Fall Alert Status (`0` = Clear, `1` = Active)
* `V2`: LED Torch Status (`0` = OFF, `1` = ON)

---

## 🚀 Setup & Installation

### 1. Required Arduino Libraries
Install the following libraries via the Arduino IDE Library Manager:
* **Blynk** by Volodymyr Shymanskyy
* **MAX30100lib** by OXullo Intersecans (`MAX30100_PulseOximeter.h`)
* **Adafruit ADXL345** & **Adafruit Unified Sensor**

> **Note:** Ensure you are using **ESP32 Arduino Core v3.x+**, as the code utilizes the updated `ledcAttach()` PWM API and `esp_now_recv_info_t` receive callback signature.

### 2. Configure MAC Addresses
Before flashing, retrieve the Wi-Fi Station MAC address of both ESP32 boards and update the peer arrays in each sketch:
* In `SafetyBand.ino`: Update `STICK_PEER_MAC[6]` with the Guardian Stick's MAC address.
* In `GuardianStick.ino`: Update `BAND_PEER_MAC[6]` with the Safety Band's MAC address.

### 3. Configure Credentials & Security
> ⚠️ **Security Warning:** Do not commit hardcoded Wi-Fi passwords or Blynk Auth Tokens to public repositories.

Update the following lines in both `.ino` files with your network and Blynk template credentials:
```cpp
#define BLYNK_TEMPLATE_ID   "YOUR_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "YOUR_TEMPLATE_NAME"
#define BLYNK_AUTH_TOKEN    "YOUR_AUTH_TOKEN"

char ssid[] = "YOUR_WIFI_SSID";
char pass[] = "YOUR_WIFI_PASSWORD";
```

### 4. Field Calibration (Optional)
Depending on the height of the user and the material of the walking stick, you may want to tune the fall detection thresholds in `GuardianStick.ino`:
* `THRESH_FREEFALL_G` (Default: `0.30` g)
* `FREEFALL_TIME_MS` (Default: `250` ms)
* `IMPACT_G` (Default: `2.0` g)
