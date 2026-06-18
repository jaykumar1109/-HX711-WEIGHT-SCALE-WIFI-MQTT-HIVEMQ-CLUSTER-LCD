# ESP32 HX711 Weight Scale with WiFi, Secure MQTT (HiveMQ), & LCD

A smart, connected weighing scale built with an **ESP32** microcontroller, an **HX711** load cell amplifier, and a **16x2 LCD display**. This project connects to WiFi, serves a responsive local web interface for calibration and zeroing (taring), and publishes real-time weight data to a secure **HiveMQ Cloud Cluster** over TLS.

---

## 🚀 Key Features

*   **Dual Interface:** View weight readings on the physical 16x2 LCD display or via a modern web interface.
*   **Web-Based Calibration:** Easily tare and calibrate the scale from any browser on the local network (no code adjustments or serial monitor required).
*   **Persistent Memory:** Calibration parameters (Offset and Scale Factor) are saved to the ESP32's non-volatile memory (EEPROM) and load automatically on boot.
*   **Secure MQTT Integration:** Publishes weight telemetry in JSON format to HiveMQ Cloud over TLS (Port `8883`).
*   **Remote Commands:** Supports remote zeroing (taring) by sending commands via an MQTT subscription topic.

---

## 🛠️ Hardware Requirements & Pin Mapping

### Component Checklist
1.  **ESP32 Development Board** (NodeMCU-32S, ESP32-WROOM-32, etc.)
2.  **HX711 Load Cell Amplifier** + **Load Cell Sensor** (e.g., 1kg, 5kg, 10kg, 20kg)
3.  **16x2 Parallel LCD Display** + **10kΩ Potentiometer** (for LCD contrast adjustment)
4.  Breadboard, jumper wires, and a 5V/3.3V power supply.

### Connection Table

| Component | Component Pin | ESP32 GPIO | Description |
| :--- | :--- | :--- | :--- |
| **HX711** | VCC | `3V3` / `5V` | Power Supply |
| | GND | `GND` | Ground |
| | **DT (DOUT)** | **GPIO 4** | Data Pin |
| | **SCK (PD_SCK)**| **GPIO 18**| Clock Pin |
| **16x2 LCD**| VSS | `GND` | Ground |
| | VDD | `5V` | Power |
| | VO | Potentiometer wiper| Contrast Control |
| | **RS** | **GPIO 13** | Register Select |
| | RW | `GND` | Read/Write Select |
| | **EN (Enable)** | **GPIO 12** | Enable signal |
| | D0 - D3 | *NC* | Not Connected (4-bit mode) |
| | **D4** | **GPIO 14** | Data Pin 4 |
| | **D5** | **GPIO 5** | Data Pin 5 |
| | **D6** | **GPIO 22** | Data Pin 6 |
| | **D7** | **GPIO 23** | Data Pin 7 |
| | A (Anode) | `5V` (with 220Ω resistor) | Backlight Anode |
| | K (Cathode) | `GND` | Backlight Cathode |

---

## 📚 Required Libraries

You must install these libraries via the **Arduino IDE Library Manager** (Sketch -> Include Library -> Manage Libraries...) before compiling:

1.  **HX711 Arduino Library** by *Bogdan Necula* (v0.7.5 or later) - Used for interfacing with the weight sensor.
2.  **LiquidCrystal** by *Arduino* - Built-in standard library for parallel LCD displays.
3.  **PubSubClient** by *Nick O'Leary* (v2.8.0 or later) - Used for connecting to the MQTT broker and handling messaging.

---

## ⚙️ Configuration Setup

Open the Arduino Sketch (`HX711_Weight_Scale_WiFi_MQTT_LCD.ino`) and configure the settings in the designated section at the top:

```cpp
// ========== WiFi Configuration ==========
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

// ========== MQTT (HiveMQ Cloud Cluster) ==========
const char* mqtt_broker = "xxxxxxxx.s1.eu.hivemq.cloud"; // Your HiveMQ Cluster Hostname
const int mqtt_port = 8883;                             // Secure TLS port
const char* mqtt_user = "YOUR_HIVEMQ_USERNAME";         // HiveMQ credentials
const char* mqtt_pass = "YOUR_HIVEMQ_PASSWORD";

// ========== MQTT Topics ==========
const char* mqtt_topic_pub = "weight/scale1/data";      // Real-time telemetry feed
const char* mqtt_topic_sub = "weight/scale1/cmd";       // Command input (e.g. "tare")
```

---

## 💻 How It Works

### 1. Startup & Calibration Loading
*   On power-up, the ESP32 reads the EEPROM memory addresses `0` and `4` to retrieve any previously saved offset and scale factor.
*   If valid parameters exist, they are loaded. If not, the scale defaults to uncalibrated parameters.
*   The scale automatically performs an initial tare operation to establish its zero-point reading.

### 2. WiFi & MQTT Connection
*   The ESP32 connects to the specified WiFi network. Its IP address is output to the LCD and Serial Monitor.
*   It then initiates a TLS secure connection to your **HiveMQ Cloud Cluster** using the username and password specified.

### 3. Local Dashboard & REST API
Navigate to the ESP32's local IP address on any web browser (e.g., `http://192.168.1.100`) to access the interface:
*   **Live Weight:** Polled every 500ms from the web browser.
*   **Tare:** Click to reset the scale to zero.
*   **Calibration:** Put a known weight (e.g., a 500g bottle), enter `500.0` in the input field, and click **Calibrate**. The new scale factor is computed, saved to EEPROM, and applied instantly.

### 4. Telemetry Publishing
Every 5 seconds, the ESP32 publishes a JSON message to `weight/scale1/data` containing the weight and connection status:
```json
{
  "weight_g": 125.4,
  "calibrated": true,
  "client_id": "ESP32_Weight_Scale",
  "ip_address": "192.168.1.100"
}
```

### 5. Remote Zeroing (Taring)
Publishing the string `tare` to the subscription topic `weight/scale1/cmd` from any external MQTT dashboard or automation controller (e.g., Node-RED, Home Assistant) will trigger a tare operation remotely.

---

## 🚀 GitHub Push Instructions

Once you have verified the files locally, you can push the project to your GitHub repository using the following Git commands in your terminal:

```bash
# 1. Initialize Git in the project root folder
git init

# 2. Add all project files
git add .

# 3. Commit your changes
git commit -m "Initial commit: ESP32 HX711 Weight Scale with WiFi, LCD, calibration WebServer, and secure HiveMQ MQTT"

# 4. Link your remote repository
git remote add origin https://github.com/jaykumar1109/-HX711-WEIGHT-SCALE-WIFI-MQTT-HIVEMQ-CLUSTER-LCD.git

# 5. Push to main branch
git branch -M main
git push -u origin main
```
