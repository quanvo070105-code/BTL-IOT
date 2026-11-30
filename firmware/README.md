# Firmware (Nguoi A)

| Thu muc | Board | Vai tro |
|---|---|---|
| `node_greenhouse/` | YoloUNO (ESP32-S3) + module Yolo:Bit | Doc cam bien, LCD, relay, AI, gui ESP-NOW |
| `sink_node/` | ESP32 (thuong hoac S3) cam USB vao PC | ESP-NOW <-> Serial JSON cho `gateway.py` |
| `node_soil_ble/` | (chua co) | Cam bien dat + BLE advertising (T03) |

Dinh dang goi: `../shared/protocol.h` (ESP-NOW) va `../shared/serial_samples.jsonl` (Serial).
`protocol.h` duoc copy vao tung sketch vi Arduino IDE chi doc file trong thu muc sketch - sua thi sua ca 3 ban.

## Cai dat (Arduino IDE 2.x)

1. Boards Manager: cai **esp32 by Espressif Systems** (3.x).
2. Library Manager: cai **ArduinoJson** (Benoit Blanchon), **DHT20** (Rob Tillaart), **LiquidCrystal I2C** (Frank de Brabander).

## Nap lan dau (theo thu tu)

1. Nap `node_greenhouse` voi `SINK_MAC` de tam 00:00..., mo Serial Monitor 115200, ghi lai dong `# Node MAC: ...`.
2. Mo `sink_node.ino`, dien `NODE_MAC` = MAC cua Node, nap len ESP32 Sink, ghi lai `# Sink MAC: ...`.
3. Dien `SINK_MAC` trong `node_greenhouse/config.h`, sua chan pin cho dung module, nap lai Node.
4. Mo Serial Monitor cua Sink: phai thay dong `{"t":"tele",...}` moi 5 s.
5. Dong Serial Monitor (de nha cong COM), tren PC chay: `python gateway.py --port COM5` (thay COM5 bang cong cua Sink).

## Test nhanh khong can Gateway

Tren Serial Monitor cua Sink (chon "Newline"), go:

```
{"t":"cmd","node":1,"seq":1,"target":"pump","value":1}
```

Relay bom phai dong va Sink in `{"t":"ack",...,"status":0,"pump":true,...}`.

## Ghi chu

- Chua co cam bien: dat `USE_DHT20 0` trong `config.h` de dung so lieu gia lap.
- LCD khong hien chu: thu `LCD_I2C_ADDR` 0x21 hoac 0x3F, chinh bien tro tuong phan sau LCD.
- AI hien la luat nguong (`classify()`); se thay bang TFLite Micro khi co `model_data.h` (T04/T05).
