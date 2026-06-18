//
//    ESP32 WEIGHT SCALE WITH WIFI, SECURE MQTT (HIVEMQ), & LCD
//    Features Web-based Calibration & Zeroing (Tare)
//    Saves calibration to EEPROM. Publishes data securely over TLS.
//

#include "HX711.h"
#include <LiquidCrystal.h>
#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

// ======================== Configuration ========================

// ========== WiFi Credentials ==========
const char* ssid = "BMTECHNO";
const char* password = "22102001";

// ========== MQTT (HiveMQ Cloud Cluster) ==========
const char* mqtt_broker = "YOUR_HIVEMQ_BROKER_ADDRESS"; // e.g. "xxxxxxxx.s1.eu.hivemq.cloud"
const int mqtt_port = 8883;                             // HiveMQ secure TLS port
const char* mqtt_user = "YOUR_HIVEMQ_USERNAME";
const char* mqtt_pass = "YOUR_HIVEMQ_PASSWORD";

// ========== MQTT Topics ==========
const char* mqtt_topic_pub = "weight/scale1/data";      // Publishes weight readings in JSON
const char* mqtt_topic_sub = "weight/scale1/cmd";       // Listens for remote commands (e.g., "tare")

// ===============================================================

// ========== Pins ==========
HX711 scale;
uint8_t dataPin = 4;
uint8_t clockPin = 18;

// LCD pins (RS, EN, D4, D5, D6, D7)
const int rs = 13, en = 12, d4 = 14, d5 = 5, d6 = 22, d7 = 23;
LiquidCrystal lcd(rs, en, d4, d5, d6, d7);

// ========== EEPROM Addresses ==========
#define EEPROM_SIZE 512
#define ADDR_OFFSET 0
#define ADDR_SCALE_FACTOR 4

// ========== Calibration Variables ==========
long calibrationOffset = 0;
float calibrationScaleFactor = 1.0;
bool isCalibrated = false;

// ========== Other Variables ==========
const int AVG_SAMPLES = 10;
float currentWeight = 0;
float rawReading = 0;

// ========== Clients & Servers ==========
WebServer server(80);
WiFiClientSecure espClient;
PubSubClient mqttClient(espClient);

unsigned long lastMqttPublish = 0;
const unsigned long MQTT_PUB_INTERVAL = 5000; // Publish telemetry every 5 seconds

// ========== Load calibration from EEPROM ==========
void loadCalibration() {
  EEPROM.begin(EEPROM_SIZE);

  // Read offset (4 bytes)
  EEPROM.get(ADDR_OFFSET, calibrationOffset);

  // Read scale factor (4 bytes)
  EEPROM.get(ADDR_SCALE_FACTOR, calibrationScaleFactor);

  // Check if values are valid
  if (calibrationOffset == 0xFFFFFFFF || calibrationOffset == 0) {
    Serial.println("No calibration found, using defaults");
    calibrationOffset = 0;
    calibrationScaleFactor = 1.0;
    isCalibrated = false;
  } else {
    Serial.println("Calibration loaded from EEPROM");
    Serial.print("Offset: ");
    Serial.println(calibrationOffset);
    Serial.print("Scale Factor: ");
    Serial.println(calibrationScaleFactor, 6);
    isCalibrated = true;
  }

  EEPROM.end();
}

// ========== Save calibration to EEPROM ==========
void saveCalibration() {
  EEPROM.begin(EEPROM_SIZE);

  EEPROM.put(ADDR_OFFSET, calibrationOffset);
  EEPROM.put(ADDR_SCALE_FACTOR, calibrationScaleFactor);

  EEPROM.commit();
  EEPROM.end();

  Serial.println("Calibration saved to EEPROM");
  Serial.print("Offset: ");
  Serial.println(calibrationOffset);
  Serial.print("Scale Factor: ");
  Serial.println(calibrationScaleFactor, 6);
}

// ========== Apply calibration to scale ==========
void applyCalibration() {
  scale.set_offset(calibrationOffset);
  scale.set_scale(calibrationScaleFactor);
  Serial.println("Calibration applied to scale");

  // Force a reading to verify calibration
  delay(100);
  float testWeight = scale.get_units(5);
  Serial.print("Verification reading: ");
  Serial.print(testWeight, 1);
  Serial.println(" grams");
}

// ========== Update live weight ==========
void updateWeight() {
  rawReading = scale.get_units(AVG_SAMPLES);
  currentWeight = (rawReading < 0) ? 0 : rawReading;
}

// ========== Publish Telemetry to MQTT ==========
void publishTelemetry() {
  if (mqttClient.connected()) {
    String payload = "{";
    payload += "\"weight_g\":" + String(currentWeight, 1) + ",";
    payload += "\"calibrated\":" + String(isCalibrated ? "true" : "false") + ",";
    payload += "\"client_id\":\"ESP32_Weight_Scale\",";
    payload += "\"ip_address\":\"" + WiFi.localIP().toString() + "\"";
    payload += "}";

    mqttClient.publish(mqtt_topic_pub, payload.c_str());
    Serial.print("Published MQTT telemetry: ");
    Serial.println(payload);
  }
}

// ========== Tare (zero the scale) ==========
void tareScale() {
  Serial.println("Taring scale...");
  scale.tare(20);
  // Update offset after tare
  calibrationOffset = scale.get_offset();
  saveCalibration(); // Save the new offset
  Serial.println("Scale tared and saved!");
  
  // Publish telemetry immediately to notify change
  updateWeight();
  publishTelemetry();
}

// ========== MQTT Message Callback ==========
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.print("] ");
  
  String msg = "";
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  Serial.println(msg);

  // Handle remote tare command
  if (msg == "tare") {
    Serial.println("Remote tare command received via MQTT!");
    tareScale();
  }
}

// ========== Reconnect to MQTT Broker ==========
void reconnectMQTT() {
  if (!mqttClient.connected()) {
    Serial.print("Attempting MQTT connection to ");
    Serial.print(mqtt_broker);
    Serial.print("...");
    
    // Create a client ID based on MAC address
    String clientId = "ESP32Scale-" + WiFi.macAddress();
    clientId.replace(":", "");

    // Attempt to connect
    if (mqttClient.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
      Serial.println("connected!");
      // Subscribe to command topic
      mqttClient.subscribe(mqtt_topic_sub);
      Serial.print("Subscribed to command topic: ");
      Serial.println(mqtt_topic_sub);
      
      // Publish initial state
      mqttClient.publish(mqtt_topic_pub, "{\"status\":\"online\"}");
    } else {
      Serial.print("failed, rc=");
      Serial.print(mqttClient.state());
      Serial.println(" (Will retry in 10s)");
    }
  }
}

// ========== Web Handlers ==========
void handleRoot();
void handleWeight();
void handleTare();
void handleCalibrate();
void handleStatus();

void setup() {
  Serial.begin(115200);

  // Initialize LCD
  lcd.begin(16, 2);
  lcd.clear();
  lcd.print("Starting...");

  // Initialize HX711
  scale.begin(dataPin, clockPin);

  // Load saved calibration
  loadCalibration();

  if (isCalibrated) {
    applyCalibration();
  } else {
    scale.set_offset(0);
    scale.set_scale(1.0);
  }

  // Auto tare
  lcd.setCursor(0, 1);
  lcd.print("Taring...");
  delay(500);
  tareScale();

  // Connect to WiFi
  lcd.clear();
  lcd.print("Connecting WiFi");
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    attempts++;
    Serial.print(".");
  }

  lcd.clear();

  if (WiFi.status() == WL_CONNECTED) {
    lcd.setCursor(0, 0);
    lcd.print("IP:");
    lcd.print(WiFi.localIP());
    lcd.setCursor(0, 1);
    lcd.print("Ready!");

    Serial.println("\nConnected!");
    Serial.print("Open browser to: http://");
    Serial.println(WiFi.localIP());
  } else {
    lcd.print("WiFi Failed!");
    lcd.setCursor(0, 1);
    lcd.print("Restart device");
  }

  // Set up secure Client
  espClient.setInsecure(); // Connect securely over TLS without root certificate management
  mqttClient.setServer(mqtt_broker, mqtt_port);
  mqttClient.setCallback(mqttCallback);

  // Setup web routes
  server.on("/", handleRoot);
  server.on("/weight", handleWeight);
  server.on("/tare", handleTare);
  server.on("/calibrate", handleCalibrate);
  server.on("/status", handleStatus);

  server.begin();
  Serial.println("Web server started!");

  delay(2000);
  lcd.clear();
}

void loop() {
  // Update weight reading continuously
  updateWeight();

  // Update LCD display
  lcd.setCursor(0, 0);
  lcd.print("W:" + String(currentWeight, 1) + "g  ");

  lcd.setCursor(0, 1);
  if (WiFi.status() == WL_CONNECTED) {
    lcd.print(WiFi.localIP());
    lcd.print(" ");
    
    // Maintain MQTT connection (Non-blocking reconnect)
    if (!mqttClient.connected()) {
      static unsigned long lastMqttRetry = 0;
      if (millis() - lastMqttRetry > 10000) { // Retry every 10 seconds
        lastMqttRetry = millis();
        reconnectMQTT();
      }
    } else {
      mqttClient.loop();
      
      // Periodic publishing
      if (millis() - lastMqttPublish > MQTT_PUB_INTERVAL) {
        lastMqttPublish = millis();
        publishTelemetry();
      }
    }
  } else {
    lcd.print("No WiFi");
  }

  // Handle web requests
  server.handleClient();

  delay(100); // Fast update loop (100ms interval)
}

// ========== Web Handlers Implementation ==========

void handleRoot() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Weight Scale Calibration</title>";
  html += "<style>";
  html += "*{margin:0;padding:0;box-sizing:border-box;}";
  html += "body{font-family:'Segoe UI',Arial,sans-serif;background:linear-gradient(135deg,#667eea 0%,#764ba2 100%);min-height:100vh;padding:20px;}";
  html += ".container{max-width:600px;margin:auto;}";
  html += ".card{background:white;border-radius:20px;padding:25px;margin-bottom:20px;box-shadow:0 10px 40px rgba(0,0,0,0.2);}";
  html += ".weight{font-size:60px;font-weight:bold;color:#667eea;text-align:center;}";
  html += ".unit{font-size:24px;color:#666;}";
  html += "h2{color:#333;margin-bottom:15px;}";
  html += "input,button{padding:12px;margin:8px 0;border:1px solid #ddd;border-radius:10px;font-size:16px;}";
  html += "button{background:#667eea;color:white;border:none;cursor:pointer;transition:0.3s;}";
  html += "button:hover{background:#5a67d8;}";
  html += ".success{background:#d4edda;color:#155724;padding:10px;border-radius:10px;margin:10px 0;}";
  html += ".info{background:#d1ecf1;color:#0c5460;padding:10px;border-radius:10px;margin:10px 0;}";
  html += ".live{display:inline-block;width:10px;height:10px;background:#4CAF50;border-radius:50%;animation:pulse 1s infinite;margin-right:5px;}";
  html += "@keyframes pulse{0%{opacity:1;}50%{opacity:0.3;}}";
  html += "pre{background:#f4f4f4;padding:10px;border-radius:10px;overflow-x:auto;}";
  html += "</style>";
  html += "</head><body>";
  html += "<div class='container'>";

  // Live weight display
  html += "<div class='card'>";
  html += "<h2>⚖️ Current Weight</h2>";
  html += "<div class='weight'>";
  html += "<span id='weight'>" + String(currentWeight, 1) + "</span>";
  html += "<span class='unit'> grams</span>";
  html += "</div>";
  html += "<div class='live'></div> Live Reading";
  html += "</div>";

  // Calibration section
  html += "<div class='card'>";
  html += "<h2>🔧 Calibration</h2>";
  html += "<div class='info'>Place a known weight on the scale</div>";
  html += "<input type='number' id='knownWeight' placeholder='Enter known weight in grams' step='any'>";
  html += "<button onclick='calibrate()'>Calibrate</button>";
  html += "<div id='calResult'></div>";
  html += "</div>";

  // Tare section
  html += "<div class='card'>";
  html += "<h2>⚖️ Tare (Zero)</h2>";
  html += "<button onclick='tare()'>Tare Scale</button>";
  html += "<div id='tareResult'></div>";
  html += "</div>";

  // Current calibration values
  html += "<div class='card'>";
  html += "<h2>📊 Calibration Info</h2>";
  html += "<div id='calInfo'>Loading...</div>";
  html += "</div>";

  html += "</div>";

  // JavaScript
  html += "<script>";
  html += "function updateWeight(){";
  html += "fetch('/weight').then(r=>r.text()).then(w=>{";
  html += "document.getElementById('weight').innerHTML=parseFloat(w).toFixed(1);";
  html += "});}";

  html += "function tare(){";
  html += "fetch('/tare').then(r=>r.text()).then(response=>{";
  html += "document.getElementById('tareResult').innerHTML='<div class=\"success\">✅ '+response+'</div>';";
  html += "setTimeout(()=>{document.getElementById('tareResult').innerHTML='';},3000);";
  html += "setTimeout(()=>{updateWeight();},500);";
  html += "});}";

  html += "function calibrate(){";
  html += "let weight=document.getElementById('knownWeight').value;";
  html += "if(!weight){alert('Enter a weight value');return;}";
  html += "fetch('/calibrate?weight='+weight).then(r=>r.text()).then(response=>{";
  html += "document.getElementById('calResult').innerHTML='<div class=\"success\">✅ '+response+'</div>';";
  html += "setTimeout(()=>{document.getElementById('calResult').innerHTML='';},5000);";
  html += "updateCalInfo();";
  html += "setTimeout(()=>{updateWeight();},500);";
  html += "});}";

  html += "function updateCalInfo(){";
  html += "fetch('/status').then(r=>r.text()).then(data=>{";
  html += "document.getElementById('calInfo').innerHTML='<pre>'+data+'</pre>';";
  html += "});}";

  html += "setInterval(updateWeight,500);";
  html += "setInterval(updateCalInfo,3000);";
  html += "updateCalInfo();";
  html += "</script>";

  html += "</body></html>";

  server.send(200, "text/html", html);
}

void handleWeight() {
  server.send(200, "text/plain", String(currentWeight, 1));
}

void handleTare() {
  tareScale();
  server.send(200, "text/plain", "Scale tared! Zero set and saved.");
}

void handleCalibrate() {
  if (server.hasArg("weight")) {
    float targetWeight = server.arg("weight").toFloat();

    if (targetWeight > 0) {
      // Get current raw reading
      float currentRawReading = scale.get_units(AVG_SAMPLES);

      // Calculate new scale factor
      calibrationScaleFactor = currentRawReading / targetWeight;

      // Get current offset
      calibrationOffset = scale.get_offset();

      // Apply new calibration immediately
      applyCalibration();

      // Save to EEPROM
      saveCalibration();
      isCalibrated = true;

      // Force an immediate weight update and publish to MQTT
      delay(200);
      updateWeight();
      publishTelemetry();

      String response = "Calibrated! Scale factor: " + String(calibrationScaleFactor, 6);
      server.send(200, "text/plain", response);

      Serial.println("=================================");
      Serial.println("CALIBRATION PERFORMED");
      Serial.print("Target weight: ");
      Serial.println(targetWeight);
      Serial.print("Raw reading: ");
      Serial.println(currentRawReading);
      Serial.print("New scale factor: ");
      Serial.println(calibrationScaleFactor, 6);
      Serial.print("Current weight: ");
      Serial.println(currentWeight, 1);
      Serial.println("=================================");
    } else {
      server.send(400, "text/plain", "Invalid weight value");
    }
  } else {
    server.send(400, "text/plain", "Missing weight parameter");
  }
}

void handleStatus() {
  String info = "=== CALIBRATION STATUS ===\n";
  info += "Offset: " + String(calibrationOffset) + "\n";
  info += "Scale Factor: " + String(calibrationScaleFactor, 6) + "\n";
  info += "Calibrated: " + String(isCalibrated ? "Yes" : "No") + "\n";
  info += "Current Reading: " + String(currentWeight, 1) + " grams\n";
  info += "MQTT Connected: " + String(mqttClient.connected() ? "Yes" : "No") + "\n";
  info += "\n=== HOW TO USE ===\n";
  info += "1. To Tare: Click 'Tare Scale' button\n";
  info += "2. To Calibrate: Put known weight, enter value, click 'Calibrate'\n";
  info += "3. Calibration saves automatically to memory\n";
  info += "4. Scale remembers calibration after power off\n";

  server.send(200, "text/plain", info);
}
