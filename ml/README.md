# ML - TinyML du bao xu huong nhiet do (T04, T05)

**Bai toan:** tu 15 phut gan nhat (nhiet do, do am, anh sang; 1 mau/phut), du bao nhiet do
**10 phut toi** se `warming` / `stable` / `cooling` (nguong 0.08 do C). Node dung ket qua de bat
quat **truoc** khi vuot nguong - luat if-else theo gia tri hien tai khong lam duoc viec nay.

| File | Vai tro |
|---|---|
| `train.py` | Tai du lieu, tao cua so, train MLP 45-24-12-3, luong tu int8, export |
| `export/model_data.h` | Model int8 (~5 KB) + thong so chuan hoa, copy vao `firmware/node_greenhouse/` |
| `export/model.tflite` | Model TFLite int8 |
| `export/metrics.json`, `export/confusion_matrix.png` | Ket qua danh gia (bang chung T05) |
| `../gateway/gateway.py --log data/greenhouse.csv` | Thu du lieu that tu nha kinh (cong cu thu thap) |

## Du lieu

- Hien tai: **UCI Occupancy Detection** - cam bien that (nhiet, am, anh sang), 1 phut/mau, ~20.000 mau, 14 ngay.
  Train: `datatraining` + 70% dau `datatest2`; val: 30% cuoi `datatest2`; test: `datatest` (tach theo thoi gian, khong tron).
- Khi co mach: chay gateway voi `--log data/greenhouse.csv` vai ngay, roi `python train.py --csv data/greenhouse.csv`.

## Ket qua (test, model int8)

Xem `export/metrics.json`. So voi baseline "ngoai suy do doc 10 phut": accuracy 77.9% vs 74.5%,
macro-F1 0.69 vs 0.63, recall lop `warming` 75% vs 58%.

## Chay lai

```
pip install -r requirements.txt
python train.py
```
