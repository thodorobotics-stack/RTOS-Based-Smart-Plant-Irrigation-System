# Báo Cáo Kỹ Thuật: Hệ Thống Tưới Cây & Chiếu Sáng Thông Minh Dựa Trên RTOS

**Dự án:** RTOS-Based Smart Plant Irrigation System  
**Nhóm thực hiện:** Nhóm 8 (Group 8)  
**Tài liệu liên quan:** [README (English)](README.md) | [README (Tiếng Việt)](README.vi.md)

---

## Tóm tắt điều hành (Executive Summary)

> **English Abstract:** This report presents the design and implementation of an IoT Smart Plant Irrigation and Lighting System built around an **ESP32** microcontroller running **FreeRTOS** dual-core multitasking. Environmental parameters (air temperature, air humidity, soil moisture, and ambient light) are acquired periodically on Core 1 and synchronized safely via a mutex (`xSensorMutex`) with cloud communication tasks on Core 0. The system integrates **Firebase Realtime Database** for telemetry, circular history logging (with NTP timestamps), and remote threshold/actuator control through a **Progressive Web App (PWA)** dashboard powered by **Chart.js**. A standalone **Wokwi** simulation environment is also provided for hardware-free functional verification.

Dự án xây dựng một hệ thống **tưới cây và chiếu sáng tự động** ứng dụng IoT và hệ điều hành thời gian thực **FreeRTOS** trên vi điều khiển **ESP32**. Hệ thống giải quyết bài toán tách biệt giữa tác vụ đọc cảm biến/điều khiển chấp hành thời gian thực với tác vụ truyền nhận mạng WiFi/Firebase có độ trễ không xác định, đồng thời cung cấp giao diện Web PWA để người dùng theo dõi biểu đồ trực quan, cấu hình ngưỡng từ xa và chuyển đổi linh hoạt giữa hai chế độ Tự động (Auto) và Thủ công (Manual).

---

## 1. Mục tiêu và Yêu cầu hệ thống

### 1.1. Mục tiêu
- Giám sát liên tục 4 thông số môi trường: **Nhiệt độ không khí (°C)**, **Độ ẩm không khí (%)**, **Độ ẩm đất (%)**, và **Cường độ ánh sáng**.
- Tự động kích hoạt **máy bơm nước** khi độ ẩm đất thấp hơn ngưỡng cài đặt, giới hạn thời gian mỗi lần tưới để tránh ngập úng.
- Tự động bật/tắt **đèn LED chiếu sáng** dựa trên cường độ ánh sáng môi trường.
- Hiển thị thông số tại chỗ trên màn hình **LCD 16×2 I2C** và đồng bộ hai chiều với **Firebase Realtime Database**.
- Xây dựng **Web Dashboard (PWA)** hoạt động trên cả máy tính và điện thoại, cập nhật thời gian thực và hỗ trợ điều khiển thủ công từ xa.
- Cung cấp kịch bản mô phỏng trên **Wokwi** để kiểm chứng mạch và thuật toán điều khiển.

### 1.2. Yêu cầu kỹ thuật
- **Độ tin cậy & tách luồng:** Tác vụ mạng (WiFi/HTTPS tới Firebase) không được làm treo hoặc trễ vòng lặp đọc cảm biến và ngắt bơm theo thời gian định trước.
- **Đồng bộ dữ liệu:** Dữ liệu cảm biến dùng chung giữa các task phải được bảo vệ tránh race condition.
- **Định danh thời gian:** Dữ liệu lịch sử phải gắn nhãn thời gian thực tế thông qua NTP.

---

## 2. Kiến trúc tổng thể hệ thống

Hệ thống được chia thành 4 lớp rõ ràng:

```mermaid
flowchart TB
    subgraph L1["1. Lớp Cảm biến & Chấp hành (Hardware)"]
        DHT["DHT11 / DHT22 (GPIO 4)"]
        SOIL["Cảm biến độ ẩm đất (GPIO 34 - ADC)"]
        LDR["Quang trở LDR (GPIO 35 - ADC)"]
        PUMP["Relay Máy bơm (GPIO 26)"]
        LED["Relay Đèn LED (GPIO 27)"]
        LCD["LCD 16x2 I2C (0x27, GPIO 21/22)"]
    end

    subgraph L2["2. Lớp Xử lý ESP32 (FreeRTOS Dual-Core)"]
        T_HW["Core 1: TaskHardware\n(Priority 2, 2000ms)"]
        MTX(("xSensorMutex"))
        T_READ["Core 0: TaskFirebaseRead\n(Priority 1, 1000ms)"]
        T_WRITE["Core 0: TaskFirebaseWrite\n(Priority 1, 5000ms)"]
    end

    subgraph L3["3. Lớp Đám mây (Cloud & Time)"]
        NTP["NTP Server\n(pool.ntp.org, GMT+7)"]
        FB[("Firebase Realtime Database\n/devices/device_001")]
    end

    subgraph L4["4. Lớp Giao diện người dùng (Web PWA)"]
        UI["HTML5 / CSS3 / Vanilla JS\n+ Chart.js + Service Worker"]
    end

    DHT & SOIL & LDR --> T_HW
    T_HW --> PUMP & LED & LCD
    T_HW <--> MTX
    MTX <--> T_WRITE
    T_READ <--> FB
    T_WRITE --> FB
    NTP -.-> T_WRITE
    FB <--> UI
```

---

## 3. Thiết kế phần cứng và Kết nối ngoại vi

### 3.1. Danh sách linh kiện & Sơ đồ chân (Pinout)

Dựa theo cấu hình tại [config.h](esp32_firmware/config.h) và sơ đồ mô phỏng [diagram.json](wokwi/diagram.json):

| Thành phần | Giao tiếp / Loại tín hiệu | Chân ESP32 | Thông số kỹ thuật / Ghi chú |
| :--- | :--- | :--- | :--- |
| **ESP32 DevKit v1** | Vi điều khiển chính | — | Dual-core Xtensa LX6, ADC 12-bit (`0–4095`, tham chiếu `3.3V`) |
| **DHT11 / DHT22** | Digital 1-wire | `GPIO 4` | `DHT11` trong `config.h`; `DHT22` trong mô phỏng Wokwi |
| **Cảm biến độ ẩm đất** | Analog (`ADC1_CH6`) | `GPIO 34` | Chân input-only của ESP32; Wokwi dùng trục `VERT` của Joystick |
| **Cảm biến ánh sáng (LDR)** | Analog (`ADC1_CH7`) | `GPIO 35` | Chân input-only của ESP32; đọc qua module quang trở (`AO`) |
| **Relay 1 (Máy bơm)** | Digital Output | `GPIO 26` | Mức `HIGH` kích hoạt bơm, `LOW` ngắt bơm |
| **Relay 2 (Đèn LED)** | Digital Output | `GPIO 27` | Mức `HIGH` bật đèn, `LOW` tắt đèn (Wokwi nối LED xanh + trở 220Ω) |
| **LCD 16×2 I2C** | I2C (`0x27`) | `GPIO 21` (SDA), `GPIO 22` (SCL) | Nguồn `3.3V`, hiển thị luân phiên 3 trang dữ liệu |

### 3.2. Chuẩn hóa dữ liệu ADC (Calibration & Mapping)
ESP32 sử dụng bộ ADC 12-bit (`0–4095`):
- **Trong firmware thực tế ([sensors.h](esp32_firmware/sensors.h)):**
  - Độ ẩm đất: `map(rawValue, 4095, 0, 0, 100)` kết hợp `constrain(..., 0, 100)` — quy ước giá trị ADC càng cao (điện áp cao, đất khô) tương ứng `0%`, giá trị thấp tương ứng `100%`.
  - Ánh sáng: `map(rawValue, 0, 4095, 0, 1023)` — quy ước `rawValue` càng lớn thì `lightLevel` càng cao (càng sáng).
- **Trong mô phỏng Wokwi ([sketch.ino](wokwi/sketch.ino)):**
  - Độ ẩm đất: `map(rawSoil, 0, 4095, 0, 100)` (Joystick kéo từ 0 lên 4095 tương ứng 0% đến 100%).
  - Ánh sáng: `map(rawLight, 4095, 0, 0, 1023)` (phù hợp đặc tính module `wokwi-photoresistor-sensor`, điện áp giảm khi ánh sáng tăng).

---

## 4. Thiết kế phần mềm Firmware trên FreeRTOS

### 4.1. Phân bổ Task và Đa nhân (Dual-Core Scheduling)

Trong [esp32_main.ino](esp32_main.ino), hàm `setup()` khởi tạo phần cứng, kết nối WiFi, đồng bộ NTP, cấu hình Firebase (`FirebaseESP32`), tạo mutex `xSensorMutex`, sau đó khởi tạo 3 FreeRTOS task cố định lên 2 nhân và kết thúc `loop()` bằng `vTaskDelete(NULL)`:

| Tên Task | Hàm thực thi | Core | Stack (bytes) | Priority | Chu kỳ | Nhiệm vụ chính |
| :--- | :--- | :---: | :---: | :---: | :---: | :--- |
| **FBRead** | `TaskFirebaseRead` | `0` | `16384` | `1` | `1000 ms` | Đọc `autoMode`, `soilMoistureThreshold`, `lightThreshold`; khi `!autoMode` thì đọc trạng thái `pump`/`led` để điều khiển relay. |
| **FBWrite** | `TaskFirebaseWrite` | `0` | `16384` | `1` | `5000 ms` | Lấy bản sao `globalSensorData` qua mutex, đẩy dữ liệu cảm biến, trạng thái relay và gọi `pushHistory()` lên Firebase. |
| **Hardware** | `TaskHardware` | `1` | `8192` | `2` | `2000 ms` | Đọc DHT + ADC, cập nhật `globalSensorData`, xoay trang LCD (mỗi 3s), thực thi logic tưới & chiếu sáng tự động. |

### 4.2. Cơ chế đồng bộ hóa (Synchronization)
- Sử dụng `SemaphoreHandle_t xSensorMutex = xSemaphoreCreateMutex()`.
- `TaskHardware` (Core 1) chiếm mutex tối đa `50 ms` (`pdMS_TO_TICKS(50)`) để ghi struct `SensorData globalSensorData` (chỉ khi `data.isValid == true`, tức đọc DHT không bị `NaN`).
- `TaskFirebaseWrite` (Core 0) chiếm mutex tối đa `50 ms` để sao chép sang biến cục bộ `dataCopy` trước khi thực hiện các lời gọi HTTPS chậm tới Firebase, đảm bảo không giữ mutex trong lúc chờ mạng.

### 4.3. Logic điều khiển tự động (Auto Control)

```mermaid
stateDiagram-v2
    [*] --> Idle: autoMode == true & pumpState == OFF
    Idle --> Watering: soilMoisture < SOIL_MOISTURE_THRESHOLD
    Watering --> Idle: millis() - pumpStartTime > PUMP_DURATION (5000ms)
    note right of Watering
        Relay bơm bật HIGH
        pumpTimerActive = true
    end note
```

- **Tưới tự động:** Chỉ kích hoạt bơm khi `soilMoisture < SOIL_MOISTURE_THRESHOLD` và bơm đang tắt (`!getPumpState()`). Khi hết `PUMP_DURATION` (`5000 ms` trong `config.h`, `7000 ms` trong Wokwi), bơm tự động tắt.
- **Chiếu sáng tự động:** Cập nhật trực tiếp `controlLED(data.lightLevel < LIGHT_THRESHOLD)` mỗi chu kỳ đọc cảm biến (`2000 ms`).
- **Chuyển chế độ Thủ công (`autoMode == false`):** `TaskHardware` bỏ qua khối lệnh tự động; `TaskFirebaseRead` đọc trực tiếp `/actuators/pump` và `/actuators/led` mỗi 1 giây để đồng bộ trạng thái điều khiển từ Web Dashboard.

### 4.4. Hiển thị LCD tại chỗ ([actuators.h](esp32_firmware/actuators.h))
Màn hình LCD 16×2 tự động xoay vòng 3 chế độ hiển thị mỗi `3000 ms`:
1. **Trang 0:** `Temp: XX.XC` / `Hum: XX.X%`
2. **Trang 1:** `Soil: XX%` / `Light: XXXX`
3. **Trang 2:** `Pump: ON/OFF` / `LED: ON/OFF`

---

## 5. Thiết kế Cơ sở dữ liệu & Đồng bộ Thời gian

### 5.1. Cấu trúc Firebase Realtime Database
Toàn bộ dữ liệu của thiết bị được lưu dưới nhánh `/devices/device_001`:

| Đường dẫn | Kiểu dữ liệu | Hướng dữ liệu | Mô tả |
| :--- | :--- | :--- | :--- |
| `/sensors/temperature` | `float` | ESP32 → Firebase → Web | Nhiệt độ môi trường (°C) |
| `/sensors/humidity` | `float` | ESP32 → Firebase → Web | Độ ẩm không khí (%) |
| `/sensors/soilMoisture` | `int` | ESP32 → Firebase → Web | Độ ẩm đất (`0–100%`) |
| `/sensors/lightLevel` | `int` | ESP32 → Firebase → Web | Cường độ ánh sáng (`0–1023`) |
| `/actuators/pump` | `bool` | 2 chiều (Auto: ESP32 ghi; Manual: Web ghi) | Trạng thái máy bơm |
| `/actuators/led` | `bool` | 2 chiều (Auto: ESP32 ghi; Manual: Web ghi) | Trạng thái đèn LED |
| `/settings/autoMode` | `bool` | Web → Firebase → ESP32 | Chế độ Tự động (`true`) / Thủ công (`false`) |
| `/settings/soilMoistureThreshold` | `int` | Web → Firebase → ESP32 | Ngưỡng độ ẩm đất kích hoạt bơm (`0–100`) |
| `/settings/lightThreshold` | `int` | Web → Firebase → ESP32 | Ngưỡng ánh sáng bật đèn (`0–1023`) |
| `/history/{0..9}` | `JSON Object` | ESP32 → Firebase | Bộ đệm vòng 10 bản ghi gần nhất kèm `timestamp` |

### 5.2. Đồng bộ NTP & Bộ đệm vòng (Circular History Buffer)
- ESP32 đồng bộ thời gian với `pool.ntp.org` tại múi giờ `GMT+7` (`gmtOffset_sec = 7 * 3600`), định dạng chuỗi `%Y-%m-%d %H:%M:%S`.
- `pushHistory()` ghi JSON vào `/devices/device_001/history/{historyIndex}` với `historyIndex` quay vòng từ `0` đến `HISTORY_LIMIT - 1` (`HISTORY_LIMIT = 10`), tránh phình dung lượng cơ sở dữ liệu theo thời gian.

---

## 6. Giao diện Web Dashboard & PWA

Mã nguồn nằm trong thư mục [web_dashboard/](web_dashboard/), sử dụng kiến trúc thuần (Vanilla JS + Firebase SDK v9.22.0 compat + Chart.js v4.3.0):

1. **Giám sát trạng thái kết nối:** Lắng nghe `.info/connected` của Firebase RTDB để đổi trạng thái badge (`Đã kết nối` / `Mất kết nối`).
2. **Bảng điều khiển (Control Panel):**
   - Công tắc `Chế độ tự động` cập nhật trực tiếp `settings/autoMode`.
   - Hai nút `Máy bơm` và `Đèn LED` tự động bị vô hiệu hóa (`disabled`) khi `autoMode = true` nhằm tránh xung đột với logic tự động trên ESP32.
3. **Thẻ cảm biến & Biểu đồ trực tiếp:**
   - Cập nhật giá trị và dấu thời gian cục bộ (`toLocaleTimeString('vi-VN')`) mỗi khi nhánh `/sensors` thay đổi.
   - Biểu đồ đường Chart.js dùng 2 trục tung (`y` bên trái cho Nhiệt độ, Độ ẩm KK, Độ ẩm đất; `y1` bên phải cho Ánh sáng), giữ tối đa `MAX_DATA_POINTS = 20` điểm gần nhất.
4. **Cài đặt ngưỡng:** Kiểm tra miền hợp lệ phía client (`0–100` cho độ ẩm đất, `0–1023` cho ánh sáng) trước khi ghi lên Firebase.
5. **Hỗ trợ PWA:** Khai báo `manifest.json` và `service-worker.js` (cache `smart-irrigation-v1`) cho phép cài đặt như ứng dụng độc lập và tải nhanh giao diện tĩnh.

---

## 7. Kiểm thử & Đánh giá kỹ thuật (Code Audit)

Qua rà soát toàn bộ mã nguồn hiện tại của dự án, các ưu điểm và vấn đề cần khắc phục được ghi nhận như sau:

### 7.1. Điểm mạnh
- Phân tách rõ tác vụ mạng (Core 0) và tác vụ thời gian thực (Core 1), stack cho tác vụ Firebase được cấp phát đủ lớn (`16384` bytes) để xử lý TLS/SSL.
- Sử dụng Mutex (`xSensorMutex`) đúng cách (copy dữ liệu nhanh ra biến cục bộ rồi nhả khóa trước khi gửi mạng).
- Có phiên bản Wokwi độc lập giúp kiểm thử phần cứng/logic nhanh chóng mà không phụ thuộc WiFi/Firebase.

### 7.2. Các vấn đề hiện có cần lưu ý / khắc phục
1. **Lỗi biên dịch ở [esp32_main.ino](esp32_main.ino):**
   - Trong [esp32_firmware/config.h](esp32_firmware/config.h), `SOIL_MOISTURE_THRESHOLD` và `LIGHT_THRESHOLD` đang được định nghĩa bằng `#define` (hằng tiền xử lý), nhưng `TaskFirebaseRead` trong `esp32_main.ino` lại thực hiện phép gán (`SOIL_MOISTURE_THRESHOLD = fbData_Read.intData();`). Điều này sẽ gây lỗi biên dịch; cần đổi thành biến toàn cục `int` (hoặc `volatile int` / bảo vệ đồng bộ).
   - File `esp32_main.ino` đặt ở thư mục gốc nhưng dùng `#include "config.h"` thay vì `#include "esp32_firmware/config.h"` (hoặc đặt cùng thư mục sketch trong Arduino IDE).
2. **Watchdog Timer:** `setup()` gọi `esp_task_wdt_deinit()` để tắt Task Watchdog. Với hệ thống IoT vận hành dài ngày, nên giữ WDT và reset định kỳ trong các task thay vì tắt hoàn toàn.
3. **Đồng bộ cấu hình giữa Firmware thật và Wokwi:** `sensors.h` dùng `DHT11` và map ngược chiều ADC so với `wokwi/sketch.ino` (`DHT22`). Khi chuyển đổi cảm biến thực tế cần hiệu chỉnh lại hai đầu giá trị `map()`.
4. **Tính năng chưa hoàn thiện trên Web Dashboard:**
   - Nhánh `/history` đã được ESP32 đẩy lên Firebase nhưng `app.js` chưa đọc nhánh này để hiển thị lịch sử khi mới mở trang.
   - `manifest.json` tham chiếu `icon-192.png` và `icon-512.png`, tuy nhiên hai tệp ảnh này chưa tồn tại trong `web_dashboard/`.
5. **An toàn thông tin:** Thông tin WiFi (`WIFI_SSID`, `WIFI_PASSWORD`) và `FIREBASE_AUTH` đang được lưu dạng plaintext trong `esp32_firmware/config.h`. Trước khi triển khai thực tế hoặc chia sẻ rộng rãi, nên tách ra file cấu hình riêng không commit hoặc dùng WiFiManager / Firebase Authentication rules chặt chẽ hơn.

---

## 8. Kết luận và Hướng phát triển

Dự án đã hoàn thiện đầy đủ luồng end-to-end từ **thu thập cảm biến đa nhiệm FreeRTOS trên ESP32**, **điều khiển chấp hành tự động/thủ công**, **đồng bộ dữ liệu đám mây Firebase**, đến **Web Dashboard PWA** và **mô phỏng Wokwi**.

**Hướng phát triển tiếp theo:**
- Sửa 2 `#define` ngưỡng thành biến động có bảo vệ mutex và bật lại Watchdog Timer cho ESP32.
- Bổ sung biểu đồ/bảng xem lịch sử `/history` trên Web Dashboard và thêm 2 file icon PWA (`icon-192.png`, `icon-512.png`).
- Chuyển từ Firebase legacy database secret sang xác thực token/email hoặc thiết lập Firebase Security Rules theo từng `device_id`.
- Tích hợp WiFiManager (captive portal) để cấu hình WiFi linh hoạt không cần nạp lại code.
