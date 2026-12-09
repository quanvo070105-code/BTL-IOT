# Smart Greenhouse – BTL IoT (HK 261)

He thong nha kinh thong minh: 2 node Yolo UNO (ESP32-S3) + Sink Freenove ESP32-S3 + ESP-NOW + BLE + Gateway Python + CoreIOT.

## Cau truc

| Thu muc | Noi dung | Phu trach |
|---|---|---|
| `firmware/` | Node nha kinh, Sink Node, node dat BLE | Nguoi A |
| `gateway/` | Gateway Python (Serial <-> MQTT CoreIOT), fake_sink | Nguoi B |
| `ml/` | Thu du lieu, train va export TinyML | Nguoi B |
| `report/` | Bao cao LaTeX + code ve so do (build: `latexmk -pdf main.tex`) | Ca nhom |
| `coreiot/` | File export dashboard, RuleChain | Nguoi B |
| `shared/` | Dinh dang goi tin dung chung (sua phai bao ca nhom) | Ca hai |
| `docs/evidence/` | Anh, log lam bang chung theo ma T/N | Ca hai |

## Firmware va che do mo phong

- `firmware/node_greenhouse`: Yolo UNO; mac dinh SIM, co the chon SIM/REAL va scenario TinyML qua Serial Monitor.
- `firmware/node_soil_ble`: Yolo UNO; mac dinh SIM, co the doi `moisture 0..100` qua Serial.
- `firmware/sink_node`: giu board Freenove ESP32-S3 cu.
- Model TinyML da co trong `ml/export/`; `ml/train.py` dong bo `model_data.h` vao firmware greenhouse.

Chi tiet lenh mo phong, build/upload va cap nhat MAC xem `firmware/README.md`. Cac node greenhouse/soil co the demo chi voi board chinh, khong can cam sensor/LCD.

## Chay Gateway voi du lieu gia lap

```
cd gateway
python -m venv ../.venv
../.venv/bin/python -m pip install -r requirements.txt   # Windows python.org: ..\.venv\Scripts\python
copy .env.example .env    # roi dien GW_TOKEN cua device GH_GATEWAY

# Cua so 1
python fake_sink.py
# Cua so 2
python gateway.py                 # mac dinh socket://127.0.0.1:7777
python gateway.py --port COM5     # khi dung Sink Node that
```

Giao dien local (T10): khi gateway chay, mo http://localhost:8080 de xem so do va bat/tat relay ngay ca khi mat Internet (`--ui-port 0` de tat).

RuleChain tu dong (T12): import `coreiot/rulechain_greenhouse_automation.json` vao CoreIOT, roi noi tu Root Rule Chain (Post telemetry) sang chain nay.

Dinh dang goi tin: xem `shared/serial_samples.jsonl` va tai lieu "Dac ta dinh dang du lieu".
