# Hệ Thống Tưới Cây & Chiếu Sáng Thông Minh Dựa Trên RTOS

[English](README.md) | [Tiếng Việt](README.vi.md) | [Báo cáo kỹ thuật (REPORT)](REPORT.md)

Hệ thống **IoT Tưới Cây và Chiếu Sáng Thông Minh** sử dụng vi điều khiển **ESP32** chạy đa nhiệm **FreeRTOS** trên 2 nhân, đồng bộ thời gian thực qua **Firebase Realtime Database**, giao diện giám sát/điều khiển **Web Dashboard (PWA)** và hỗ trợ mô phỏng phần cứng trên **Wokwi**.

---

## Tính năng chính

- **Firmware đa nhiệm FreeRTOS trên ESP32:**
  - **Core 0:** Chạy các tác vụ mạng (`TaskFirebaseRead` đọc lệnh/cài đặt mỗi 1 giây, `TaskFirebaseWrite` gửi dữ liệu cảm biến & lịch sử mỗi 5 giây).
  - **Core 1:** Chạy tác vụ phần cứng thời gian thực (`TaskHardware` mỗi 2 giây) để đọc cảm biến, hiển thị LCD 16×2 I2C và thực thi logic tự động.
  - Chia sẻ dữ liệu cảm biến an toàn giữa các task bằng Mutex (`xSensorMutex`).
- **Hai chế độ hoạt động (Tự động & Thủ công):**
  - **Chế độ Tự động (`autoMode = true`):** Tự bật máy bơm trong khoảng thời gian `PUMP_DURATION` khi độ ẩm đất dưới ngưỡng `soilMoistureThreshold`, đồng thời tự bật/tắt đèn LED theo ngưỡng ánh sáng `lightThreshold`.
  - **Chế độ Thủ công (`autoMode = false`):** Cho phép người dùng bật/tắt trực tiếp máy bơm và đèn LED từ Web Dashboard.
- **Đồng bộ Cloud & Bộ đệm lịch sử:**
  - Đồng bộ thời gian thực qua Firebase Realtime Database tại node `devices/device_001`.
  - Đồng bộ giờ qua NTP (`pool.ntp.org`, múi giờ GMT+7) và lưu bộ đệm vòng 10 bản ghi gần nhất tại `/history/0..9`.
- **Web Dashboard (PWA):**
  - Hiển thị trực quan 4 thông số: Nhiệt độ, Độ ẩm không khí, Độ ẩm đất, Cường độ ánh sáng và trạng thái kết nối Firebase.
  - Biểu đồ **Chart.js** cập nhật trực tiếp với 2 trục tung (tối đa 20 điểm dữ liệu gần nhất).
  - Cho phép chỉnh ngưỡng độ ẩm đất và ánh sáng từ xa; hỗ trợ cache offline qua `service-worker.js`.
- **Hỗ trợ mô phỏng Wokwi:**
  - Có sẵn mã nguồn độc lập (`wokwi/sketch.ino`) và sơ đồ mạch (`wokwi/diagram.json`) để chạy thử logic không cần phần cứng thật hoặc Firebase.

---

## Kiến trúc hệ thống

```mermaid
flowchart LR
    subgraph Hardware["Phần cứng ESP32 (FreeRTOS)"]
        S["Cảm biến: DHT11/22, Độ ẩm đất ADC, LDR ADC"] -->|"Core 1: TaskHardware (2s)"| M["xSensorMutex + Logic Tự động"]
        M --> LCD["LCD 16x2 I2C (0x27)"]
        M --> R["Relay Bơm (GPIO 26) & Relay LED (GPIO 27)"]
        M <-->|"Core 0: FBWrite (5s) / FBRead (1s)"| FBClient["FirebaseESP32 + NTP"]
    end

    FBClient <-->|"HTTPS / Realtime"| RTDB[("Firebase Realtime Database\n/devices/device_001")]
    RTDB <-->|"Firebase JS SDK v9"| Web["Web Dashboard (PWA + Chart.js)"]
```

---

## Cấu trúc thư mục

```text
.
├── esp32_main.ino                # Chương trình chính ESP32 (FreeRTOS + Firebase + NTP)
├── esp32_firmware/
│   ├── config.h                  # Cấu hình WiFi, Firebase, chân GPIO, ngưỡng & chu kỳ
│   ├── sensors.h                 # Hàm đọc DHT11, độ ẩm đất (ADC), ánh sáng (LDR)
│   ├── actuators.h               # Điều khiển Relay bơm/LED và hiển thị LCD 16x2 I2C
│   └── test_simple.ino           # Sketch test Serial và nhấp nháy LED chân 2
├── web_dashboard/
│   ├── index.html                # Giao diện Web Dashboard
│   ├── style.css                 # Giao diện dark-theme responsive
│   ├── app.js                    # Kết nối Firebase, xử lý điều khiển & biểu đồ Chart.js
│   ├── firebase-config.js        # Cấu hình Firebase Web SDK
│   ├── manifest.json             # Cấu hình PWA
│   └── service-worker.js         # Service Worker cache tài nguyên offline
├── wokwi/
│   ├── sketch.ino                # Code mô phỏng Wokwi (không dùng Firebase)
│   ├── diagram.json              # Sơ đồ nối dây mô phỏng trên Wokwi
│   ├── libraries.txt             # Danh sách thư viện cho Wokwi
│   └── wokwi.toml                # Cấu hình giả lập Wokwi
├── README.md                     # Tài liệu tiếng Anh
├── README.vi.md                  # Tài liệu tiếng Việt
└── REPORT.md                     # Báo cáo kỹ thuật chi tiết của dự án
```

---

## Sơ đồ nối chân phần cứng (ESP32)

| Linh kiện | Chân ESP32 | Ghi chú |
| :--- | :--- | :--- |
| **Cảm biến DHT11 / DHT22** | `GPIO 4` | `DHT11` ở `config.h`, `DHT22` ở `wokwi/sketch.ino` |
| **Cảm biến độ ẩm đất** | `GPIO 34` | Ngõ vào Analog (`ADC1`); trên Wokwi mô phỏng bằng trục `VERT` của Joystick |
| **Cảm biến ánh sáng (LDR)** | `GPIO 35` | Ngõ vào Analog (`ADC1`) |
| **Relay Máy bơm** | `GPIO 26` | Ngõ ra Digital (`HIGH` = BẬT, `LOW` = TẮT) |
| **Relay Đèn LED** | `GPIO 27` | Ngõ ra Digital (`HIGH` = BẬT, `LOW` = TẮT) |
| **Màn hình LCD 16×2 I2C (`0x27`)** | `GPIO 21` (SDA), `GPIO 22` (SCL) | Luân phiên hiển thị Nhiệt độ/Độ ẩm, Đất/Ánh sáng, Bơm/LED mỗi 3 giây |

---

## Cấu trúc dữ liệu Firebase Realtime Database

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

## Hướng dẫn cài đặt và chạy thử

### 1. Nạp Firmware cho ESP32
1. **Cài thư viện:** Cài đặt các thư viện sau trong Arduino IDE hoặc PlatformIO:
   - `Firebase ESP32 Client` (`FirebaseESP32.h`)
   - `DHT sensor library` (`DHT.h`)
   - `LiquidCrystal I2C` (`LiquidCrystal_I2C.h`)
2. **Lưu ý cấu trúc thư mục biên dịch:** Arduino IDE yêu cầu file `.ino` và các file header cục bộ (`config.h`, `sensors.h`, `actuators.h`) nằm cùng một thư mục sketch (hoặc sửa đường dẫn thành `#include "esp32_firmware/..."`).
3. **Cấu hình:** Chỉnh thông tin WiFi và Firebase trong `esp32_firmware/config.h`:
   ```cpp
   #define WIFI_SSID "TEN_WIFI_CUA_BAN"
   #define WIFI_PASSWORD "MAT_KHAU_WIFI"
   #define FIREBASE_HOST "your-project-default-rtdb.firebasedatabase.app"
   #define FIREBASE_AUTH "YOUR_DATABASE_SECRET"
   ```
   > **Lưu ý sửa lỗi biên dịch:** Trong `esp32_firmware/config.h`, `SOIL_MOISTURE_THRESHOLD` và `LIGHT_THRESHOLD` đang được khai báo bằng `#define`, nhưng `esp32_main.ino` lại gán giá trị mới cho chúng khi đọc từ Firebase. Cần đổi 2 `#define` này thành biến `int` (ví dụ `int SOIL_MOISTURE_THRESHOLD = 30;`) trước khi biên dịch.

### 2. Chạy Web Dashboard
1. Kiểm tra cấu hình Firebase Web SDK trong `web_dashboard/firebase-config.js`.
2. Khởi chạy một static web server tại thư mục `web_dashboard/` (bắt buộc để chạy Service Worker/PWA):
   ```bash
   cd web_dashboard
   python -m http.server 8080
   ```
3. Mở trình duyệt truy cập `http://localhost:8080`.

### 3. Chạy mô phỏng trên Wokwi
1. Mở thư mục `wokwi/` bằng extension **Wokwi Simulator** trên VS Code (hoặc đưa 3 file `sketch.ino`, `diagram.json`, `libraries.txt` lên [wokwi.com](https://wokwi.com)).
2. Chạy mô phỏng và thay đổi giá trị DHT22, LDR, Joystick (`VERT`) để kiểm tra cơ chế tự động bật bơm và đèn LED.

---

## Tác giả

Thực hiện bởi **Nhóm 8 (Group 8)** — Smart Irrigation System.
