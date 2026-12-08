# Firmware — Người A

Mỗi board là một PlatformIO project độc lập. Mở đúng folder node đang nạp, không build từ folder `firmware/` tổng.

| Project | Board / SoC | Vai trò |
|---|---|---|
| `node_greenhouse/` | **Yolo UNO / ESP32-S3** | Sensor DHT20/LDR tùy chọn, LCD tùy chọn, relay logic, ESP-NOW telemetry + command/ACK, TinyML |
| `sink_node/` | **Freenove ESP32-S3 (board cũ)** | ESP-NOW ↔ Serial JSON, BLE scanner; không đổi board Sink |
| `node_soil_ble/` | **Yolo UNO / ESP32-S3** | ADC soil tùy chọn + BLE advertising |

## Chế độ mô phỏng khi chỉ có board chính

Cả hai node ngoại vi mặc định boot vào SIM nên không đòi cảm biến/LCD. Mở Serial Monitor `115200`:

- Greenhouse: `sim on/off`, `scenario stable/warming/cooling`, `lcd on/off`, `status`, `help`. Chỉ dùng `lcd on` khi thật sự gắn LCD.
- Soil: `sim on/off`, `moisture 0..100`, `status`, `help`.

SIM vẫn phát đúng giao thức xuống Sink: greenhouse gửi ESP-NOW `TelemetryMsg` 14 byte mỗi 5 giây; soil phát manufacturer data BLE 11 byte mỗi 10 giây, advertising mỗi giây.

## Layer convention

- `drivers/`: phần cứng cụ thể.
- `services/`: nghiệp vụ và chọn SIM/REAL.
- `communication/`: ESP-NOW/BLE transport.
- `processing/`: validation, sequence, command logic.
- `app/`: state machine, Serial console, lịch chạy.
- `common/`: pin/ID/interval/calibration/feature flags.

## Build / Upload trong VS Code + PlatformIO

- `firmware/node_greenhouse` → environment `yolo_uno`.
- `firmware/node_soil_ble` → environment `yolo_uno`.
- Sink project → environment `freenove_esp32_s3_wroom` (giữ board cũ).

Ba project dùng 115200 baud. `shared/protocol.h` phải cùng phiên bản giữa greenhouse và Sink. Phiên bản mới là `PROTO_VER=2`, vì mã nhãn TinyML đã đổi sang `cooling/stable/warming/not_ready`.

## MAC trước khi ghép ESP-NOW

Sau khi nạp Greenhouse Node, copy STA MAC từ Serial Monitor vào `GH_NODE_MAC` trong Sink `include/common/app_config.h`. `GH_SINK_MAC` ở greenhouse phải đúng STA MAC của Sink trong `shared/device.md`. Soil Node chỉ phát BLE nên không cần khai báo MAC trong Sink.

## Phần cứng thật cần hiệu chuẩn/xác nhận

- Greenhouse: I2C DHT20/LCD dùng SDA11/SCL12; LDR A0=GPIO1. Hiệu chuẩn dark/bright thực tế.
- Soil: ADC A0=GPIO1. Hiệu chuẩn raw đầu dò khô/ướt thực tế.
- LCD mặc định tắt. Relay GPIO mặc định disable để tránh điều khiển nhầm tải khi chưa có sơ đồ module xác nhận.
