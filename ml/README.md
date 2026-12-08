# ML — TinyML dự báo xu hướng nhiệt độ (T04, T05)

**Bài toán:** từ 15 mẫu theo phút gần nhất (nhiệt độ, độ ẩm, ánh sáng), dự đoán xu hướng nhiệt độ sau 10 phút: `cooling`, `stable`, `warming`. Ngưỡng tạo nhãn trong `train.py` là 0.08 °C.

## File model hiện có

| File | Vai trò |
|---|---|
| `train.py` | Tạo cửa sổ 45 feature, train MLP 45-24-12-3, lượng tử int8 và export |
| `export/model.tflite` | TFLite int8 model (~5 KB) |
| `export/model_data.h` | Model dạng C array + mean/std + thông tin quantization |
| `export/metrics.json`, `export/confusion_matrix.png` | Kết quả đánh giá hiện có |
| `../firmware/node_greenhouse/include/model/model_data.h` | Bản header được firmware include khi build |

Model đã được train và có trong repo; không cần train lại để thử firmware hiện tại. `train.py` đã export header tới cả `ml/export/model_data.h` và `firmware/node_greenhouse/include/model/model_data.h`, nên khi train lại hai file được cập nhật đồng thời.

## Tiền xử lý phải giữ đúng

Input có 45 feature theo thứ tự:

1. 15 giá trị `temp[k] - temp[current]` (cũ nhất → mới nhất).
2. 15 giá trị `humi[k] - humi[current]`.
3. 15 giá trị `light[k] / 100`.

Mỗi feature được chuẩn hóa theo mean/std từ tập train, sau đó lượng tử int8 bằng scale/zero-point trong `model_data.h`. Firmware gom telemetry 5 giây thành trung bình mỗi phút để tạo chuỗi 15 bước. Không đưa trực tiếp 15 mẫu 5 giây vào model.

## Firmware integration

- `node_greenhouse/src/services/tinyml_service.cpp`: TFLite Micro runtime, preprocessing, quantization, inference và confidence.
- `GH_ENABLE_TINYML=1` trong `node_greenhouse/include/common/app_config.h`.
- PlatformIO dependency: `nickjgniklu/ESP_TF @ ^2.1.1`; compile flags ESP-NN cho ESP32-S3.
- SIM mode dựng sẵn 15 mẫu lịch sử giả lập để demo suy luận ngay. REAL mode chờ đủ 15 mẫu trung bình theo phút (~15 phút) trước lần suy luận đầu tiên.

## Dữ liệu và giới hạn kết quả

Model hiện được train trên UCI Occupancy Detection, không phải dữ liệu thực tế của nhà kính nhóm. Chỉ số trong `export/metrics.json` là kết quả trên tập test UCI; không nên coi là độ chính xác đã được xác thực trong nhà kính. Khi có dữ liệu cảm biến thật, thu CSV bằng Gateway rồi chạy `python train.py --csv path/to/greenhouse.csv`.

```powershell
python -m pip install -r requirements.txt
python train.py
```
