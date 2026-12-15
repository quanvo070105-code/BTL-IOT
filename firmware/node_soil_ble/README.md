# node_soil_ble — Yolo UNO (ESP32-S3)

Firmware node độ ẩm đất. Board đã đổi sang Yolo UNO như Greenhouse Node; project mặc định chạy chỉ bằng board, không cần cắm đầu dò đất.

## 1. Chức năng

- Driver ADC đọc chân A0 (GPIO1 trong variant Yolo UNO hiện tại), lấy trung bình nhiều mẫu.
- Service chuẩn hóa hai điểm khô/ướt thành độ ẩm `0..100%`; hỗ trợ cả hai chiều biến thiên ADC.
- Mặc định dùng dữ liệu mô phỏng, không khởi tạo/đọc ADC.
- BLE legacy advertising Local Name `SOIL_BLE_01`, interval 1 giây; cập nhật dữ liệu/sequence mỗi 10 giây.
- Manufacturer Data đúng 11 byte theo parser Sink.

## 2. Điều khiển mô phỏng qua Serial Monitor

Mở Monitor ở `115200 baud`, gõ lệnh và nhấn Enter:

| Lệnh | Tác dụng |
|---|---|
| `help` | Hiện hướng dẫn |
| `status` | Xem nguồn dữ liệu và giá trị hiện tại |
| `sim on` | Bật mô phỏng, ngừng đọc ADC |
| `sim off` | Tắt mô phỏng, đọc đầu dò đất thật ở A0 |
| `moisture 0` đến `moisture 100` | Đổi độ ẩm giả lập khi SIM đang bật |

Mặc định `sim on`, độ ẩm bắt đầu ở 45%. Khi chạy SIM, byte độ ẩm trong manufacturer data thay đổi theo lệnh `moisture`. `batt=3.70 V` là giá trị placeholder cố định để qua kiểm tra phạm vi của Sink khi node đang cấp USB; không phải số đo pin thực.

## 3. Cấu trúc layer

```text
node_soil_ble/
├── boards/yolo_uno.json
├── variants/yolo_uno/pins_arduino.h
├── include/
│   ├── app/             # console và vòng đời node
│   ├── common/          # board, pin, interval, calibration
│   ├── communication/   # đóng gói manufacturer data + BLE
│   ├── domain/          # SoilReading
│   ├── drivers/         # ADC input
│   └── services/        # SIM/REAL, conversion
└── src/                 # implementation tương ứng
```

## 4. Manufacturer Data — 11 byte

| Byte | Nội dung | Giá trị/định dạng |
|---:|---|---|
| 0–1 | Company ID | `0xFFFF` (little-endian `FF FF`) |
| 2–3 | Magic | ASCII `GH` |
| 4 | Protocol version | `PROTO_VER` (`2`) |
| 5 | Node ID | `0x02` |
| 6–7 | Sequence | `uint16_t`, little-endian |
| 8 | Soil moisture | `0..100` (%) |
| 9–10 | Battery | điện áp × 100, `uint16_t` little-endian |

Giữ đúng Company ID, Magic, độ dài, thứ tự byte và version; thay đổi phải đồng thời cập nhật parser của Sink.

## 5. Pin và hiệu chuẩn khi có đầu dò

- Board: local PlatformIO board definition `yolo_uno` / ESP32-S3.
- `SOIL_ADC_PIN=1`: A0 theo variant Yolo UNO hiện dùng.
- `SOIL_ADC_DRY_RAW`: đo thực tế khi đầu dò khô/ngoài không khí.
- `SOIL_ADC_WET_RAW`: đo thực tế tại mức ướt đã quy ước.

Cắm Moisture Sensor (OhStem) vào cổng **vàng** `A1 - A0`. Gõ `probe` trong Serial Monitor rồi nhúng đầu dò vào nước: chân nào đổi giá trị là chân đúng (nếu là A1 thì sửa `SOIL_ADC_PIN = 2`), đồng thời ghi lại raw khô/ướt.

Các raw mặc định 3000/1400 chỉ là giá trị khởi tạo, chưa phải calibration của đầu dò cụ thể. Khi chưa có đầu dò, giữ SIM.

## 6. Build / Upload

1. Mở riêng folder `firmware/node_soil_ble` trong VS Code.
2. Chọn environment `yolo_uno`.
3. Build rồi Upload, Monitor ở `115200 baud`.
4. Nếu upload lần đầu thất bại, dùng BOOT/RESET để đưa Yolo UNO vào bootloader.

Soil Node và Greenhouse Node dùng cùng board definition/variant nhưng là hai PlatformIO project độc lập.
