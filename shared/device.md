--- THONG TIN BOARD SINK NODE ---
MAC Address (String): E0:72:A1:D5:64:B0
MAC Array (C++):      {0xE0, 0x72, 0xA1, 0xD5, 0x64, 0xB0}
Board: Freenove ESP32-S3 (giu nguyen board Sink hien tai)

--- THONG TIN HAI NODE ---
Greenhouse Node: Yolo UNO / ESP32-S3; Wi-Fi STA MAC: CHUA_NAP_FIRMWARE
Soil BLE Node:   Yolo UNO / ESP32-S3; Wi-Fi STA MAC: CHUA_NAP_FIRMWARE

Sau khi nap firmware, lay MAC tu Serial Monitor 115200 va cap nhat tai day.
Chi can cap nhat GH_NODE_MAC trong firmware/sink_node/include/common/app_config.h
bang MAC cua Greenhouse Node truoc khi ghep ESP-NOW. Soil Node chi phat BLE, khong can cau hinh MAC vao Sink.
