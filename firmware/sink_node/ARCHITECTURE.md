# Kiến trúc firmware Sink Node

## 1. Sơ đồ tổng thể

```text
                           SINK NODE

  ESP-NOW callback                         NimBLE scan callback
        |                                          |
        v                                          v
 EspNowTransport RX queue                 BleScanner RX queue
        |                                          |
        v                                          v
 ESP-NOW worker (Core 0)                  BLE worker (Core 1)
   - đọc header                              - phân tích AD structure
   - validate Telemetry / ACK                - decode payload Soil
   - lọc sequence                            - lọc sequence
        |                                          |
        +------------------+-----------------------+
                           |
                           v
                     AppEvent queue
                           |
                           v
                   AppController::update()
                     - consume AppEvent
                     - quản lý CMD/ACK
                     - phục hồi BLE scan
                     - báo queue / sequence counters
                           |
              +------------+-------------+
              |                          |
              v                          v
       SerialInterface              EspNowTransport
       - JSON output                - gửi CmdMsg
       - parse JSON CMD
```

`main.cpp` chỉ còn `setup()` và `loop()`. Toàn bộ logic ứng dụng được điều phối từ `AppController`.

## 2. Vai trò của từng layer

| Layer | Nhiệm vụ | File chính |
|---|---|---|
| `common` | Cấu hình và kiểu dữ liệu nhỏ được dùng ở nhiều module trong firmware | `app_config.h`, `soil_decode.h` |
| `communication` | Làm việc với phần cứng và chuyển dữ liệu thô vào queue; không xử lý nghiệp vụ protocol | `espnow_transport.*`, `ble_scanner.*`, `serial_interface.*` |
| `processing` | Decode, validate, lọc bản tin trùng và quản lý transaction | `ble_parser.*`, `telemetry_validator.*`, `sequence_manager.*`, `command_manager.*`, `app_event.h` |
| `app` | Lắp ghép các layer, tạo worker task và điều phối luồng ứng dụng | `app_controller.*` |
| `main.cpp` | Entry point theo Arduino framework | `setup()`, `loop()` |

`common` chỉ chứa cấu hình/kiểu dữ liệu riêng của firmware. Định nghĩa gói tin truyền qua radio phải nằm ở `shared/protocol.h`.

## 3. Vì sao callback không xử lý toàn bộ packet?

Callback ESP-NOW và BLE được gọi từ context của stack radio/Bluetooth. Callback chỉ nên làm các việc ngắn: kiểm tra điều kiện cơ bản, copy payload/RSSI và đẩy vào FreeRTOS queue. Việc parse JSON, validate protocol, lọc sequence và ghi Serial được chuyển sang task/loop riêng.

Cách chia này giúp:

- Callback không phải làm công việc nặng hoặc chờ xử lý nghiệp vụ.
- BLE và ESP-NOW có thể được xử lý độc lập ở hai worker task.
- JSON được ghi tại một nơi duy nhất (`AppController::update()` qua `SerialInterface`), tránh các dòng JSON bị ghi xen kẽ.

ESP32-S3 vẫn dùng chung subsystem RF 2.4 GHz cho Wi-Fi và BLE. Việc pin task vào Core 0/Core 1 không có nghĩa là hai radio hoạt động độc lập hoặc đồng thời tuyệt đối.

## 4. Luồng ESP-NOW Telemetry / ACK

1. `EspNowTransport` khởi tạo Wi-Fi STA, đặt channel, khởi tạo ESP-NOW, đăng ký MAC Node và callback nhận.
2. Callback kiểm tra MAC nguồn, chiều dài packet, lấy RSSI từ đúng packet rồi copy vào `EspNowRxItem` và đẩy vào RX queue.
3. ESP-NOW worker đọc queue và tách `MsgHeader`.
4. `TelemetryValidator` kiểm tra header và các trường dữ liệu. Telemetry tiếp tục qua `SequenceManager` để loại gói trùng/cũ và đếm sequence gap.
5. ACK được validate nhưng không lọc sequence. Gateway có thể restart và bắt đầu lại command sequence; `CommandManager` sẽ đối chiếu ACK theo `ack_seq` và node ID.
6. Packet hợp lệ được chuyển thành `AppEvent`, rồi đẩy vào application event queue.
7. `AppController` lấy event ở `loop()` và gọi `SerialInterface` để phát JSON một dòng.

## 5. Luồng BLE từ Soil Node

1. NimBLE callback lấy raw advertising payload và RSSI rồi copy vào queue của `BleScanner`.
2. BLE worker dùng `BleParser` duyệt các AD structure, tìm Manufacturer Specific Data (`AD type = 0xFF`) và kiểm tra company ID, magic bytes, version, node ID.
3. `BleParser` decode sequence, độ ẩm đất và điện áp pin thành `SoilDecode`.
4. `SequenceManager` loại các advertisement lặp cùng sequence và đếm các sequence bị bỏ qua.
5. Dữ liệu được đưa vào application event queue và chỉ được `SerialInterface` phát JSON trong main loop.

## 6. Luồng CMD từ Gateway

1. `SerialInterface` đọc dữ liệu Serial theo từng dòng `\n`, bỏ qua dòng debug bắt đầu bằng `#` và parse JSON `t = "cmd"`.
2. CMD hợp lệ được đổi thành `CmdMsg` và đưa vào queue của `CommandManager`.
3. CMD có tham số không hợp lệ được phản hồi JSON ACK status `1` ngay trên Serial.
4. `CommandManager` chỉ cho phép một CMD đang chờ ACK tại một thời điểm. Hàm `nextAction()` quyết định gửi lần đầu, retry hay timeout.
5. `AppController` gửi CMD bằng `EspNowTransport::send()`.
6. Khi ACK từ Node đến, worker chuyển ACK thành `AppEvent`; main loop gọi `CommandManager::handleAck()` để kết thúc transaction nếu khớp.
7. Nếu hết số lần retry, Sink phát ACK JSON status `3` cho Gateway.

**Lưu ý status:** protocol dùng chung quy định Node ACK chỉ có status `0`, `1`, `2`. Status `3` là mã thông báo timeout do Sink tự sinh cho Gateway, không phải ACK được Node gửi qua ESP-NOW.

## 7. Cấu hình cần thay đổi

Trong `include/common/app_config.h`:

- Thay `GH_NODE_MAC` bằng Wi-Fi MAC thật của `GH_NODE_01`.
- Điều chỉnh queue depth, task stack/priority, retry interval và timeout nếu cần.
- Điều chỉnh thời gian reset sequence nếu chu kỳ gửi của Node thay đổi.

Trong `shared/protocol.h`:

- `PROTO_VER` và `ESPNOW_CHANNEL` phải thống nhất giữa Gateway, Sink và Node.
- Nếu sửa packed struct, cần cập nhật code ở cả hai đầu và giữ kích thước gói tin thống nhất. Các `static_assert` trong `app_controller.cpp` giúp phát hiện thay đổi kích thước ngoài dự kiến.

Nếu thay format BLE Manufacturer Data, cần cập nhật đồng thời encoder trên Soil Node và decoder `BleParser` trên Sink.

## 8. Điểm bắt đầu khi đọc code

Đọc theo thứ tự sau để hiểu luồng mà không bị ngợp:

1. `src/main.cpp`: entry point, chỉ gọi controller.
2. `src/app/app_controller.cpp`: xem cách module được ghép và hai worker task giao tiếp bằng `AppEvent`.
3. `include/processing/app_event.h`: hiểu kiểu dữ liệu truyền từ worker về main loop.
4. `src/communication/espnow_transport.cpp` và `ble_scanner.cpp`: xem callback chỉ copy dữ liệu vào queue như thế nào.
5. `src/processing/telemetry_validator.cpp`, `ble_parser.cpp`, `sequence_manager.cpp`: xem cách dữ liệu thô thành dữ liệu hợp lệ.
6. `src/processing/command_manager.cpp`: xem state machine CMD/ACK và retry.
7. `src/communication/serial_interface.cpp`: xem mapping dữ liệu ứng dụng sang JSON và parse CMD từ Gateway.

## 9. Ghi chú build

Project giữ nguyên PlatformIO environment và dependencies từ project gốc. `platformio.ini` đang dùng `-I../../shared`; vì vậy với layout workspace trong gói, PlatformIO project phải nằm tại `firmware/sink_node` và protocol nằm tại `shared/protocol.h`.
