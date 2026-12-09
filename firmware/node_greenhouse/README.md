# node_greenhouse — Yolo UNO (ESP32-S3)

Firmware node nhà kính, chia layer để có thể thay driver cảm biến/LCD/relay hoặc model TinyML mà không phải sửa `main.cpp`. Project mặc định chạy được chỉ với board Yolo UNO, không cần cắm cảm biến hay LCD.

## 1. Chức năng và luồng dữ liệu

- ESP-NOW unicast gửi `TelemetryMsg` 14 byte đến Sink mỗi 5 giây, channel 1.
- Nhận `CmdMsg`, cập nhật trạng thái logic pump/fan/LED/mode, chống lệnh trùng theo `seq`, trả `AckMsg`.
- Fail-safe hiện tại: nếu không nhận command từ Sink quá 60 giây thì tắt trạng thái pump. Sink trong repo chưa phát heartbeat định kỳ, do đó đây là timeout theo command chứ chưa phải heartbeat liên tục.
- SensorService có hai nguồn: SIM (mặc định, không khởi tạo I2C/ADC) và REAL (DHT20 + LDR).
- LCD 1602 I2C tùy chọn, mặc định tắt; chỉ khởi tạo bus khi nhận lệnh `lcd on`.
- TinyML dùng model int8 đã train tại `ml/export/model_data.h`, được đồng bộ vào `include/model/model_data.h`. Model dự báo xu hướng nhiệt độ trong 10 phút tới: `cooling`, `stable`, `warming`.

## 2. Điều khiển mô phỏng qua Serial Monitor

Mở PlatformIO Monitor ở `115200 baud`, gõ lệnh và nhấn Enter. Mặc định SIM đang bật; không cần sensor/LCD để gửi telemetry và chạy thử model.

| Lệnh | Tác dụng |
|---|---|
| `help` | Hiện hướng dẫn lệnh |
| `status` | Xem nguồn cảm biến, kịch bản, LCD, TinyML, ESP-NOW |
| `sim on` | Bật dữ liệu mô phỏng, ngừng đọc DHT20/LDR |
| `sim off` | Tắt mô phỏng, khởi tạo DHT20/LDR thật |
| `scenario stable` | Mô phỏng nhiệt độ ổn định |
| `scenario warming` | Mô phỏng xu hướng tăng nhiệt nhẹ |
| `scenario cooling` | Mô phỏng xu hướng giảm nhiệt |
| `scenario hotdry` | Mô phỏng xu hướng giảm nhiệt và giảm độ ẩm |
| `scenario dark` | Mô phỏng xu hướng nhiệt độ ổn định nhưng ánh sáng thấp |
| `lcd on` / `lcd off` | Bật/tắt LCD tùy chọn (chỉ dùng `lcd on` khi đã cắm LCD) |

Khi SIM được bật hoặc đổi scenario, firmware tạo **15 mẫu lịch sử giả lập 1 phút** để model có thể suy luận ngay. Đây chỉ là dữ liệu dựng để kiểm tra đường chạy firmware, không phải phép đo môi trường. Khi chuyển sang REAL, history bị xóa và model đợi đủ 15 mẫu trung bình theo phút trước khi dự đoán. Sensor telemetry vẫn phát mỗi 5 giây.

`scenario warming`/`cooling` là kịch bản đầu vào thử nghiệm, không ép nhãn AI; kết quả do model thực sự suy luận. Kiểm tra `ai_label`/`ai_conf` trong Serial JSON ở Sink/Gateway.

## 3. Cấu trúc layer

```text
node_greenhouse/
├── boards/yolo_uno.json
├── variants/yolo_uno/pins_arduino.h
├── include/
│   ├── app/             # vòng đời và điều phối node
│   ├── common/          # pin, MAC, lịch, feature flags
│   ├── communication/   # ESP-NOW transport
│   ├── domain/          # SensorData, AiResult
│   ├── drivers/         # DHT20, LDR, LCD, relay
│   ├── model/           # model_data.h được train/export
│   ├── processing/      # command, sequence, ACK
│   └── services/        # SensorService, TinyMlService
└── src/                 # implementation tương ứng từng layer
```

- `drivers`: truy cập trực tiếp phần cứng.
- `services`: chọn SIM/REAL, gom mẫu theo phút, tiền xử lý và suy luận AI.
- `communication`: truyền raw ESP-NOW packet.
- `processing`: xác thực command, chống trùng và tạo ACK.
- `app`: điều phối lịch chạy, Serial console, LCD và telemetry.

## 4. Đấu nối phần cứng (module OhStem trên Yolo UNO)

Mỗi cổng Grove 4 chân của Yolo UNO mang **2 GPIO** (nhãn `D4 - D3` = GPIO7 / GPIO6). Module chỉ dùng 1 chân SIG, nên firmware xuất lệnh ra **cả 2 GPIO** của cổng; chân còn lại là NC trên module nên không ảnh hưởng.

| Thiết bị | Module | Cổng trên Yolo UNO | GPIO |
|---|---|---|---|
| Nhiệt độ/độ ẩm | DHT20 (I2C, 0x38) | Cổng **đỏ** I2C bất kỳ | SDA 11 / SCL 12 |
| Ánh sáng | Light Sensor (analog) | Cổng **vàng** `A1 - A0` | 1 (A0), dự phòng 2 (A1) |
| Quạt | Mini fan (transistor, mức HIGH = chạy) | Cổng **trắng** `D4 - D3` | 6 + 7 |
| Bơm | Module USB output + bơm mini USB | Cổng **trắng** `D6 - D5` | 8 + 9 |
| Đèn | RGB LED 4 × WS2812 (NeoPixel) | Cổng **trắng** `D8 - D7` | 10 + 17 |
| LCD 1602 | Tùy chọn, mặc định tắt | Cổng đỏ I2C | 0x27 |

Kiểm tra nhanh sau khi nạp (Serial Monitor 115200):

1. `probe`: in giá trị ADC của A0/A1 và quét I2C. Phải thấy `0x38` (DHT20). Che/mở cảm biến ánh sáng: chân nào đổi giá trị là chân đúng; nếu là A1 thì sửa `GH_LIGHT_SENSOR_PIN = 2`.
2. `out fan on`, `out pump on`, `out led on` rồi `... off`: quạt quay, bơm chạy, 4 LED sáng tím (grow light).
3. `sim off`: chuyển sang đọc cảm biến thật. Ghi lại giá trị ADC khi che tối / chiếu sáng để chỉnh `GH_LIGHT_ADC_DARK_RAW` và `GH_LIGHT_ADC_BRIGHT_RAW`.

Màu/độ sáng LED: `GH_LED_COLOR_R/G/B`, `GH_LED_BRIGHTNESS`. Tắt toàn bộ đầu ra (chỉ giữ trạng thái logic): `GH_RELAYS_ENABLED 0`. Trên env `esp32dev` đầu ra tự tắt vì GPIO6-11 của ESP32 thường là chân flash.

## 5. Build / Upload

1. Mở riêng folder `firmware/node_greenhouse` trong VS Code.
2. PlatformIO chọn environment `yolo_uno`.
3. Build trước, sau đó Upload. Monitor ở `115200 baud`.
4. Nếu lần đầu không vào bootloader tự động: giữ BOOT, nhấn RESET, thả RESET rồi thả BOOT và Upload lại.

`platformio.ini` sử dụng custom board definition `yolo_uno` và pin variant kèm theo project. Thư viện TinyML `nickjgniklu/ESP_TF @ ^2.1.1` chạy TFLite Micro trên ESP32; các cờ ESP-NN/ESP32-S3 được bật để tối ưu kernel.

## 6. Đồng bộ với Sink/Gateway

- `GH_NODE_ID=0x01`, `ESPNOW_CHANNEL=1`, `PROTO_VER=2` phải thống nhất trong `shared/protocol.h` và Sink.
- `GH_SINK_MAC` trong `include/common/app_config.h` là MAC Wi-Fi STA của Sink.
- Sau khi nạp, lấy MAC STA của Greenhouse Node từ Serial và cập nhật `GH_NODE_MAC` ở Sink `include/common/app_config.h`.
- Sink chuyển mã AI sang chuỗi `cooling`, `stable`, `warming`, `not_ready`; Gateway chỉ forward các trường JSON sang CoreIOT.
- Nếu thay `shared/protocol.h`, cần build/nạp lại cả Greenhouse Node và Sink cùng một phiên bản.
