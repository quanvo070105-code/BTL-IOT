"""Train TinyML model (T05): du bao xu huong nhiet do 10 phut toi.

Bai toan: tu 15 phut gan nhat (nhiet do, do am, anh sang - moi phut 1 mau),
du doan nhiet do 10 phut toi se TANG / ON DINH / GIAM. Node dung ket qua nay
de bat quat SOM, truoc khi vuot nguong - viec ma luat if-else theo gia tri
hien tai khong lam duoc.

Du lieu: UCI Occupancy Detection (cam bien that: nhiet do, do am, anh sang,
lay mau 1 phut, ~20.000 mau, 14 ngay). Tai tu ban sao tren GitHub.
Khi co du lieu that tu nha kinh (data_logger.py), chay voi --csv de train lai.

Chay:  python train.py                 # tai du lieu UCI, train, export
       python train.py --csv data/greenhouse.csv   # du lieu tu data_logger
Ket qua trong ml/export/: model.tflite, model_data.h, metrics.json, confusion_matrix.png
"""
import argparse
import json
import os
import urllib.request

import numpy as np
import pandas as pd
import tensorflow as tf
from sklearn.metrics import classification_report, confusion_matrix, f1_score, recall_score

HERE = os.path.dirname(os.path.abspath(__file__))
DATA_DIR = os.path.join(HERE, "data")
EXPORT_DIR = os.path.join(HERE, "export")
UCI_URL = "https://raw.githubusercontent.com/LuisM78/Occupancy-detection-data/master/{}.txt"
UCI_FILES = {"train": "datatraining", "val": "datatest2", "test": "datatest"}

WINDOW = 15        # so phut lich su dua vao model
HORIZON = 10       # du bao sau bao nhieu phut
THRESH = 0.08      # |delta T| > THRESH (do C) moi tinh la tang / giam
LIGHT_MAX = 1700.0 # lux -> 100 %
LABELS = ["cooling", "stable", "warming"]
SEED = 42


def load_uci(name: str) -> pd.DataFrame:
    os.makedirs(DATA_DIR, exist_ok=True)
    path = os.path.join(DATA_DIR, f"uci_{name}.txt")
    if not os.path.exists(path):
        print(f"Tai {name} ...")
        urllib.request.urlretrieve(UCI_URL.format(name), path)
    d = pd.read_csv(path)
    d["ts"] = pd.to_datetime(d["date"])
    d = d.rename(columns={"Temperature": "temp", "Humidity": "humi"})
    d["light"] = (d["Light"] / LIGHT_MAX * 100).clip(0, 100)
    return d[["ts", "temp", "humi", "light"]].sort_values("ts").reset_index(drop=True)


def load_logger_csv(path: str) -> pd.DataFrame:
    """CSV tu data_logger.py (mau 5 s) -> trung binh moi phut."""
    d = pd.read_csv(path, parse_dates=["ts"])
    d = d.set_index("ts")[["temp", "humi", "light"]].resample("1min").mean().interpolate(limit=3).dropna()
    return d.reset_index()


def make_windows(d: pd.DataFrame):
    """Tao mau (X, y). Dac trung tuong doi so voi gia tri hien tai -> khong phu thuoc moc tuyet doi."""
    t, h, l = d["temp"].to_numpy(), d["humi"].to_numpy(), d["light"].to_numpy()
    xs, ys, slope_pred = [], [], []
    for i in range(WINDOW - 1, len(d) - HORIZON):
        sl = slice(i - WINDOW + 1, i + 1)
        feat = np.concatenate([t[sl] - t[i], h[sl] - h[i], l[sl] / 100.0])
        delta = t[i + HORIZON] - t[i]
        xs.append(feat)
        ys.append(0 if delta < -THRESH else (2 if delta > THRESH else 1))
        # baseline: ngoai suy tuyen tinh do doc 10 phut gan nhat
        slope = (t[i] - t[i - 10]) / 10.0
        p = slope * HORIZON
        slope_pred.append(0 if p < -THRESH else (2 if p > THRESH else 1))
    return np.array(xs, np.float32), np.array(ys, np.int64), np.array(slope_pred)


def build_model(n_in: int) -> tf.keras.Model:
    return tf.keras.Sequential([
        tf.keras.layers.Input(shape=(n_in,)),
        tf.keras.layers.Dense(24, activation="relu"),
        tf.keras.layers.Dense(12, activation="relu"),
        tf.keras.layers.Dense(len(LABELS), activation="softmax"),
    ])


def to_c_array(data: bytes, name: str) -> str:
    lines = []
    for i in range(0, len(data), 12):
        lines.append("  " + ", ".join(f"0x{b:02x}" for b in data[i:i + 12]) + ",")
    return (f"alignas(16) const unsigned char {name}[] = {{\n" + "\n".join(lines)
            + f"\n}};\nconst unsigned int {name}_len = {len(data)};\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--csv", help="CSV tu data_logger.py (neu co du lieu nha kinh that)")
    ap.add_argument("--epochs", type=int, default=40)
    args = ap.parse_args()
    tf.random.set_seed(SEED)
    np.random.seed(SEED)

    if args.csv:
        d = load_logger_csv(args.csv)
        n = len(d)
        parts = {"train": d.iloc[: int(n * .7)], "val": d.iloc[int(n * .7): int(n * .85)], "test": d.iloc[int(n * .85):]}
        source = os.path.basename(args.csv)
    else:
        tr, v2, te = (load_uci(UCI_FILES[k]) for k in ("train", "val", "test"))
        cut = int(len(v2) * 0.7)
        parts = {"train": [tr, v2.iloc[:cut]], "val": v2.iloc[cut:], "test": te}
        source = "UCI Occupancy Detection (LuisM78/Occupancy-detection-data)"

    def windows(v):
        if isinstance(v, list):  # nhieu doan lien tuc -> cat cua so rieng tung doan roi ghep
            ws = [make_windows(x) for x in v]
            return tuple(np.concatenate(z) for z in zip(*ws))
        return make_windows(v)

    sets = {k: windows(v) for k, v in parts.items()}
    Xtr, ytr, _ = sets["train"]
    Xva, yva, _ = sets["val"]
    Xte, yte, base_te = sets["test"]

    mean, std = Xtr.mean(0), Xtr.std(0) + 1e-6
    norm = lambda x: (x - mean) / std  # noqa: E731

    counts = np.bincount(ytr, minlength=3)
    # trong so lop dang can bac 2: uu tien bat duoc "warming" nhung khong bao dong qua nhieu
    cw = {i: float(np.sqrt(len(ytr) / (3 * max(c, 1)))) for i, c in enumerate(counts)}
    print("So mau train/val/test:", len(ytr), len(yva), len(yte), "| phan bo lop train:", dict(zip(LABELS, counts.tolist())))

    model = build_model(Xtr.shape[1])
    model.compile(optimizer=tf.keras.optimizers.Adam(1e-3), loss="sparse_categorical_crossentropy", metrics=["accuracy"])
    model.fit(norm(Xtr), ytr, validation_data=(norm(Xva), yva), epochs=args.epochs, batch_size=64,
              class_weight=cw, verbose=2,
              callbacks=[tf.keras.callbacks.EarlyStopping(patience=6, restore_best_weights=True)])

    # ---- danh gia (float) ----
    pred = model.predict(norm(Xte), verbose=0).argmax(1)
    acc = float((pred == yte).mean())
    base_acc = float((base_te == yte).mean())
    print("\nModel:", classification_report(yte, pred, labels=[0, 1, 2], target_names=LABELS, digits=3, zero_division=0))
    print("Baseline ngoai suy do doc:", classification_report(yte, base_te, labels=[0, 1, 2], target_names=LABELS, digits=3, zero_division=0))

    # ---- luong tu hoa int8 + export ----
    os.makedirs(EXPORT_DIR, exist_ok=True)
    rep = norm(Xtr[np.random.choice(len(Xtr), min(500, len(Xtr)), replace=False)])
    conv = tf.lite.TFLiteConverter.from_keras_model(model)
    conv.optimizations = [tf.lite.Optimize.DEFAULT]
    conv.representative_dataset = lambda: ([r[None, :]] for r in rep)
    conv.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    conv.inference_input_type = tf.int8
    conv.inference_output_type = tf.int8
    tfl = conv.convert()
    open(os.path.join(EXPORT_DIR, "model.tflite"), "wb").write(tfl)

    interp = tf.lite.Interpreter(model_content=tfl)
    interp.allocate_tensors()
    inp, out = interp.get_input_details()[0], interp.get_output_details()[0]
    in_s, in_z = inp["quantization"]
    out_s, out_z = out["quantization"]
    q_pred = []
    for x in norm(Xte):
        interp.set_tensor(inp["index"], np.clip(np.round(x / in_s + in_z), -128, 127).astype(np.int8)[None, :])
        interp.invoke()
        q_pred.append(int(interp.get_tensor(out["index"])[0].argmax()))
    q_acc = float((np.array(q_pred) == yte).mean())

    cm = confusion_matrix(yte, q_pred, labels=[0, 1, 2])
    macro = float(f1_score(yte, q_pred, labels=[0, 1, 2], average="macro", zero_division=0))
    base_macro = float(f1_score(yte, base_te, labels=[0, 1, 2], average="macro", zero_division=0))
    warm_rec = float(recall_score(yte, q_pred, labels=[2], average="macro", zero_division=0))
    base_warm_rec = float(recall_score(yte, base_te, labels=[2], average="macro", zero_division=0))
    metrics = {
        "source": source, "window_min": WINDOW, "horizon_min": HORIZON, "threshold_C": THRESH,
        "n_train": int(len(ytr)), "n_test": int(len(yte)),
        "accuracy_float": round(acc, 4), "accuracy_int8": round(q_acc, 4), "accuracy_baseline_slope": round(base_acc, 4),
        "macro_f1_int8": round(macro, 4), "macro_f1_baseline": round(base_macro, 4),
        "warming_recall_int8": round(warm_rec, 4), "warming_recall_baseline": round(base_warm_rec, 4),
        "confusion_matrix_int8": cm.tolist(), "labels": LABELS,
        "model_size_bytes": len(tfl), "params": int(model.count_params()),
    }
    json.dump(metrics, open(os.path.join(EXPORT_DIR, "metrics.json"), "w"), indent=2)

    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        fig, ax = plt.subplots(figsize=(4.6, 4))
        ax.imshow(cm, cmap="Blues")
        ax.set_xticks(range(3), LABELS); ax.set_yticks(range(3), LABELS)
        ax.set_xlabel("Du doan (int8)"); ax.set_ylabel("Thuc te")
        for i in range(3):
            for j in range(3):
                ax.text(j, i, cm[i, j], ha="center", va="center", color="white" if cm[i, j] > cm.max() / 2 else "black")
        ax.set_title(f"Macro-F1 {macro:.2f} (baseline {base_macro:.2f})\nRecall 'warming' {warm_rec:.0%} (baseline {base_warm_rec:.0%})", fontsize=9)
        fig.tight_layout(); fig.savefig(os.path.join(EXPORT_DIR, "confusion_matrix.png"), dpi=130)
    except ImportError:
        pass

    # ---- model_data.h cho firmware ----
    f = lambda a: ", ".join(f"{v:.6f}f" for v in a)  # noqa: E731
    header = f"""// model_data.h - sinh tu ml/train.py, KHONG sua tay
// Du bao xu huong nhiet do {HORIZON} phut toi tu {WINDOW} mau 1 phut gan nhat.
// Test (int8): accuracy {q_acc:.3f}, macro-F1 {macro:.3f}, recall warming {warm_rec:.3f}
// Baseline ngoai suy do doc: macro-F1 {base_macro:.3f}, recall warming {base_warm_rec:.3f} | du lieu: {source}
#pragma once
#include <stdint.h>

#define TREND_WINDOW   {WINDOW}
#define TREND_N_INPUT  {Xtr.shape[1]}
#define TREND_N_CLASS  3      // 0 cooling, 1 stable, 2 warming
#define TREND_IN_SCALE {in_s:.8f}f
#define TREND_IN_ZERO  {int(in_z)}
#define TREND_OUT_SCALE {out_s:.8f}f
#define TREND_OUT_ZERO  {int(out_z)}

// Dac trung (moi mang dai TREND_WINDOW, cu nhat -> moi nhat):
//   [0..14]  temp[k] - temp_hien_tai   (do C)
//   [15..29] humi[k] - humi_hien_tai   (%RH)
//   [30..44] light[k] / 100            (light % chia 100)
// Chuan hoa truoc khi luong tu: x_norm = (x - MEAN) / STD
static const float TREND_MEAN[TREND_N_INPUT] = {{{f(mean)}}};
static const float TREND_STD[TREND_N_INPUT]  = {{{f(std)}}};
static const char *const TREND_LABELS[TREND_N_CLASS] = {{"cooling", "stable", "warming"}};

{to_c_array(tfl, "g_trend_model")}"""
    model_header_paths = [
        os.path.join(EXPORT_DIR, "model_data.h"),
        os.path.join(HERE, "..", "firmware", "node_greenhouse", "include", "model", "model_data.h"),
    ]
    for model_header_path in model_header_paths:
        os.makedirs(os.path.dirname(model_header_path), exist_ok=True)
        with open(model_header_path, "w", encoding="utf-8") as model_file:
            model_file.write(header)
    print("Model header exported to:", *model_header_paths, sep="\n  ")
    print(json.dumps(metrics, indent=2))


if __name__ == "__main__":
    main()
