# RTOS-Based Smart Plant Irrigation System

[English](README.md) | [Tiếng Việt](README.vi.md) | [Technical Report (VI)](REPORT.md)

An IoT **Smart Plant Irrigation and Lighting System** built on **ESP32** with **FreeRTOS** dual-core multitasking, **Firebase Realtime Database** synchronization, a **Progressive Web App (PWA)** monitoring dashboard, and a **Wokwi** hardware simulation environment.

---

## Key Features

- **Dual-Core FreeRTOS Firmware (`ESP32`):**
  - **Core 0** handles network and cloud I/O (`TaskFirebaseRead` every 1s, `TaskFirebaseWrite` every 5s).
  - **Core 1** handles real-time sensor acquisition, 16×2 I2C LCD rotation, and actuator automation (`TaskHardware` every 2s).
  - Thread-safe sensor data sharing via a FreeRTOS Mutex (`xSensorMutex`).
- **Automatic & Manual Control Modes:**
  - **Auto Mode:** Automatically activates the water pump for a fixed watering duration (`PUMP_DURATION`) when soil moisture drops below `soilMoistureThreshold`, and switches the grow LED based on `lightThreshold`.
  - **Manual Mode:** Allows remote control of the pump and LED relays directly from the web dashboard.
- **Cloud Sync & Historical Buffer:**
  - Real-time synchronization with Firebase Realtime Database (`devices/device_001`).
  - NTP time synchronization (`pool.ntp.org`, GMT+7) and a 10-slot circular history buffer (`/history/0..9`).
- **Responsive Web Dashboard (PWA):**
  - Live sensor cards (Temperature, Air Humidity, Soil Moisture, Light Level) and connection indicator.
  - Interactive dual-axis **Chart.js** live graph (last 20 data points).
  - Remote threshold configuration and offline asset caching via `service-worker.js`.
- **Wokwi Simulation Support:**
  - Standalone simulation sketch (`wokwi/sketch.ino`) and wiring diagram (`wokwi/diagram.json`) for testing without physical hardware or Firebase.

---

## System Architecture

```mermaid
flowchart LR
    subgraph Hardware["ESP32 Hardware (FreeRTOS)"]
        S["Sensors: DHT11/22, Soil ADC, LDR ADC"] -->|"Core 1: TaskHardware (2s)"| M["xSensorMutex + Auto Logic"]
        M --> LCD["LCD 16x2 I2C (0x27)"]
        M --> R["Pump Relay (GPIO 26) & LED Relay (GPIO 27)"]
        M <-->|"Core 0: FBWrite (5s) / FBRead (1s)"| FBClient["FirebaseESP32 + NTP"]
    end

    FBClient <-->|"HTTPS / Realtime"| RTDB[("Firebase Realtime Database\n/devices/device_001")]
    RTDB <-->|"Firebase JS SDK v9"| Web["Web Dashboard (PWA + Chart.js)"]
```

---

## Project Structure

```text
.
├── esp32_main.ino                # Main ESP32 FreeRTOS + Firebase + NTP firmware
├── esp32_firmware/
│   ├── config.h                  # WiFi, Firebase, GPIO pins, thresholds & intervals
│   ├── sensors.h                 # DHT11, Soil Moisture ADC, and LDR reading helpers
│   ├── actuators.h               # Relay control (Pump/LED) and 16x2 I2C LCD display
│   └── test_simple.ino           # Minimal Serial & onboard LED blink test sketch
├── web_dashboard/
│   ├── index.html                # Dashboard UI layout
│   ├── style.css                 # Dark-theme responsive styling
│   ├── app.js                    # Firebase listeners, controls & Chart.js logic
│   ├── firebase-config.js        # Firebase Web SDK initialization
│   ├── manifest.json             # PWA manifest
│   └── service-worker.js         # PWA offline cache worker
├── wokwi/
│   ├── sketch.ino                # Standalone Wokwi simulation sketch (no Firebase)
│   ├── diagram.json              # Wokwi circuit diagram (ESP32, DHT22, LDR, Joystick, Relays, LCD)
│   ├── libraries.txt             # Required Arduino libraries for Wokwi
│   └── wokwi.toml                # Wokwi simulator configuration
├── README.md                     # English documentation
├── README.vi.md                  # Vietnamese documentation
└── REPORT.md                     # Detailed technical project report
```

---

## Hardware & Pinout

| Component | ESP32 Pin | Notes |
| :--- | :--- | :--- |
| **DHT11 / DHT22** (Temp & Humidity) | `GPIO 4` | `DHT11` in `config.h`, `DHT22` in `wokwi/sketch.ino` |
| **Soil Moisture Sensor** | `GPIO 34` | Analog input (`ADC1_CH6`); simulated via joystick `VERT` in Wokwi |
| **Light Sensor (LDR)** | `GPIO 35` | Analog input (`ADC1_CH7`) |
| **Water Pump Relay** | `GPIO 26` | Digital output (`HIGH` = ON, `LOW` = OFF) |
| **Grow LED Relay** | `GPIO 27` | Digital output (`HIGH` = ON, `LOW` = OFF) |
| **LCD 16×2 (I2C `0x27`)** | `GPIO 21` (SDA), `GPIO 22` (SCL) | Rotates Temp/Hum, Soil/Light, Pump/LED every 3s |

---

## Firebase Realtime Database Schema

```json
{
  "devices": {
    "device_001": {
      "sensors": {
        "temperature": 28.5,
        "humidity": 65.0,
        "soilMoisture": 45,
        "lightLevel": 512
      },
      "actuators": {
        "pump": false,
        "led": false
      },
      "settings": {
        "autoMode": true,
        "soilMoistureThreshold": 30,
        "lightThreshold": 200
      },
      "history": {
        "0": {
          "timestamp": "2026-12-04 08:30:00",
          "temperature": 28.5,
          "humidity": 65.0,
          "soilMoisture": 45,
          "lightLevel": 512
        }
      }
    }
  }
}
```

---

## Getting Started

### 1. ESP32 Firmware Setup
1. **Dependencies:** Install the following libraries in Arduino IDE or PlatformIO:
   - `Firebase ESP32 Client` (`FirebaseESP32.h`)
   - `DHT sensor library` (`DHT.h`)
   - `LiquidCrystal I2C` (`LiquidCrystal_I2C.h`)
2. **Folder Layout Note:** Arduino IDE expects `.ino` files and local headers (`config.h`, `sensors.h`, `actuators.h`) to reside in the same sketch directory (or use `#include "esp32_firmware/..."`). Copy `esp32_main.ino` alongside the headers in `esp32_firmware/` (or update the `#include` paths) before compiling.
3. **Configuration:** Update WiFi credentials and Firebase settings in `esp32_firmware/config.h`:
   ```cpp
   #define WIFI_SSID "YOUR_WIFI_SSID"
   #define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
   #define FIREBASE_HOST "your-project-default-rtdb.firebasedatabase.app"
   #define FIREBASE_AUTH "YOUR_DATABASE_SECRET"
   ```
   > **Note on compilation:** In `esp32_firmware/config.h`, `SOIL_MOISTURE_THRESHOLD` and `LIGHT_THRESHOLD` are currently `#define` constants, whereas `esp32_main.ino` reassigns them at runtime from Firebase. Change those two macros to `int` variables (e.g., `int SOIL_MOISTURE_THRESHOLD = 30;`) before compiling.

### 2. Web Dashboard Setup
1. Update `web_dashboard/firebase-config.js` with your Firebase Web App credentials if using your own Firebase project.
2. Serve `web_dashboard/` using any HTTP server (required for Service Worker / PWA):
   ```bash
   cd web_dashboard
   python -m http.server 8080
   ```
3. Open `http://localhost:8080` in your browser.

### 3. Wokwi Simulation
1. Open the `wokwi/` folder in VS Code with the **Wokwi Simulator** extension (or upload `wokwi/sketch.ino`, `wokwi/diagram.json`, and `wokwi/libraries.txt` to [wokwi.com](https://wokwi.com)).
2. Start the simulation and adjust the DHT22, LDR, and Analog Joystick (`VERT`) to test automatic pump and LED triggers.

---

## Credits

Developed by **Group 8** — Smart Irrigation System.
