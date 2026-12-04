#include <WiFi.h>
#include <FirebaseESP32.h>
#include "esp_task_wdt.h" 
#include "config.h"
#include "sensors.h"
#include "actuators.h"
#include <time.h>

// ============================================
// Firebase Objects
// ============================================
FirebaseData fbData_Read;
FirebaseData fbData_Write;
FirebaseAuth auth;
FirebaseConfig config;

// ============================================
bool autoMode = true;
SensorData globalSensorData;
SemaphoreHandle_t xSensorMutex;

// ============================================
// NTP CONFIG
// ============================================
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 7 * 3600;
const int daylightOffset_sec = 0;

void setupNTP() {
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  Serial.println("⌛ Syncing NTP time...");
  delay(2000);

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    Serial.println("❌ Failed to obtain time");
    return;
  }
  Serial.println("✓ NTP Time Synced!");
}

String getTimeString() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return "NTP_ERROR";

  char buffer[30];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buffer);
}

// ============================================
// WiFi
// ============================================
void connectWiFi() {
  Serial.println("\n🌐 Connecting to WiFi...");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  if (WiFi.status() == WL_CONNECTED) Serial.println("\n✓ WiFi Connected!");
  else Serial.println("\n✗ WiFi Connection Failed!");
}

void setupFirebase() {
  Serial.println("\n🔥 Setting up Firebase...");
  config.host = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  fbData_Read.setBSSLBufferSize(1024, 1024);
  fbData_Read.setResponseSize(1024);
  fbData_Write.setBSSLBufferSize(1024, 1024);
  fbData_Write.setResponseSize(1024);
}

// ============================================
// HISTORY BUFFER
// ============================================
int historyIndex = 0;
const int HISTORY_LIMIT = 10;

void pushHistory(SensorData d) {
  String basePath = "/devices/" + String(DEVICE_ID) + "/history/";
  String path = basePath + String(historyIndex);
  String timeStr = getTimeString();

  FirebaseJson json;
  json.set("timestamp", timeStr);
  json.set("temperature", d.temperature);
  json.set("humidity", d.humidity);
  json.set("soilMoisture", d.soilMoisture);
  json.set("lightLevel", d.lightLevel);

  Firebase.setJSON(fbData_Write, path, json);

  historyIndex++;
  if (historyIndex >= HISTORY_LIMIT) historyIndex = 0;

  Serial.println("📌 Saved History: " + timeStr);
}

// ============================================
// TASKS
// ============================================
void TaskFirebaseRead(void *pvParameters) {
  String basePath = "/devices/" + String(DEVICE_ID);
  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      // AUTO MODE
      if (Firebase.getBool(fbData_Read, basePath + "/settings/autoMode")) {
        autoMode = fbData_Read.boolData();
        Serial.print("⚙️ Auto Mode = ");
        Serial.println(autoMode ? "ON" : "OFF");
      }
      // SOIL THRESHOLD
      if (Firebase.getInt(fbData_Read, basePath + "/settings/soilMoistureThreshold")) {
        SOIL_MOISTURE_THRESHOLD = fbData_Read.intData();
        Serial.print(">>> UPDATED Soil Threshold = ");
        Serial.println(SOIL_MOISTURE_THRESHOLD);
      } else {
        Serial.println("❌ Failed to read soilThreshold from Firebase");
      }
      // LIGHT THRESHOLD
      if (Firebase.getInt(fbData_Read, basePath + "/settings/lightThreshold")) {
        LIGHT_THRESHOLD = fbData_Read.intData();
        Serial.print(">>> UPDATED Light Threshold = ");
        Serial.println(LIGHT_THRESHOLD);
      }
      // MANUAL MODE
      if (!autoMode) {
        if (Firebase.getBool(fbData_Read, basePath + "/actuators/pump"))
          controlPump(fbData_Read.boolData());

        if (Firebase.getBool(fbData_Read, basePath + "/actuators/led"))
          controlLED(fbData_Read.boolData());
      }
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

void TaskHardware(void *pvParameters) {
  unsigned long pumpStartTime = 0;
  bool pumpTimerActive = false;
  for (;;) {
    SensorData data = readAllSensors();
    if (data.isValid) {
      if (xSemaphoreTake(xSensorMutex, pdMS_TO_TICKS(50))) {
        globalSensorData = data;
        xSemaphoreGive(xSensorMutex);
      }
      updateLCD(data.temperature, data.humidity, data.soilMoisture, data.lightLevel);
      Serial.print("Soil = ");
      Serial.print(data.soilMoisture);
      Serial.print(" | Threshold = ");
      Serial.print(SOIL_MOISTURE_THRESHOLD);
      Serial.print(" | Pump = ");
      Serial.println(getPumpState() ? "ON" : "OFF");
      if (autoMode) {
        if (data.soilMoisture < SOIL_MOISTURE_THRESHOLD && !getPumpState()) {
          Serial.println("💧 Pump ON (Soil below threshold)");
          controlPump(true);
          pumpStartTime = millis();
          pumpTimerActive = true;
        }
        if (pumpTimerActive && (millis() - pumpStartTime > PUMP_DURATION)) {
          Serial.println("🛑 Pump OFF (Timeout reached)");
          controlPump(false);
          pumpTimerActive = false;
        }
        controlLED(data.lightLevel < LIGHT_THRESHOLD);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(SENSOR_READ_INTERVAL));
  }
}

void TaskFirebaseWrite(void *pvParameters) {
  String basePath = "/devices/" + String(DEVICE_ID);
  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      SensorData dataCopy;
      if (xSemaphoreTake(xSensorMutex, pdMS_TO_TICKS(50))) {
        dataCopy = globalSensorData;
        xSemaphoreGive(xSensorMutex);
      }
      Firebase.setFloat(fbData_Write, basePath + "/sensors/temperature", dataCopy.temperature);
      Firebase.setFloat(fbData_Write, basePath + "/sensors/humidity", dataCopy.humidity);
      Firebase.setInt(fbData_Write, basePath + "/sensors/soilMoisture", dataCopy.soilMoisture);
      Firebase.setInt(fbData_Write, basePath + "/sensors/lightLevel", dataCopy.lightLevel);
      Firebase.setBool(fbData_Write, basePath + "/actuators/pump", getPumpState());
      Firebase.setBool(fbData_Write, basePath + "/actuators/led", getLEDState());
      pushHistory(dataCopy);
      Serial.println("✓ Firebase Updated");
    }
    vTaskDelay(pdMS_TO_TICKS(FIREBASE_UPDATE_INTERVAL));
  }
}

// ============================================
// MAIN
// ============================================
void setup() {
  Serial.begin(115200);
  esp_task_wdt_deinit();

  initSensors();
  initActuators();
  connectWiFi();

  if (WiFi.status() == WL_CONNECTED) {
    setupNTP();
    setupFirebase();
  }

  xSensorMutex = xSemaphoreCreateMutex();

  xTaskCreatePinnedToCore(TaskFirebaseRead, "FBRead", 16384, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(TaskFirebaseWrite, "FBWrite", 16384, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(TaskHardware, "Hardware", 8192, NULL, 2, NULL, 1);

  Serial.println("✓ FreeRTOS System Started!");
}

void loop() { 
  vTaskDelete(NULL);
}