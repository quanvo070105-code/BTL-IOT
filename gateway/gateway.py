"""IoT Gateway (ban 0.3): Sink Node <-> MQTT Gateway API cua CoreIOT, ca 2 chieu.

Chieu len : dong JSON 'tele'/'ble'/'ack' -> v1/gateway/telemetry, attributes.
Chieu xuong: v1/gateway/rpc (setPump/setFan/setLed/get*/getStatus) va
             shared attribute 'mode' -> dong 'cmd' xuong Sink, cho 'ack' roi tra loi RPC.

Cach chay:
  python gateway.py --port socket://127.0.0.1:7777   # voi fake_sink.py (2 cua so)
  python gateway.py --port COM5                      # voi Sink Node that
  them --dry de chi in ra, khong gui MQTT
"""
import argparse
import csv
import json
import os
import threading
import time

from history_store import HistoryStore
from assistant import GreenhouseAssistant

import paho.mqtt.client as mqtt
import serial
from dotenv import load_dotenv

load_dotenv()
HOST = os.getenv("COREIOT_HOST", "app.coreiot.io")
PORT = int(os.getenv("COREIOT_PORT", "1883"))
TOKEN = os.getenv("GW_TOKEN", "")

# node_id -> (ten device tren CoreIOT, Device Profile)
DEVICES = {1: ("GH_NODE_01", "greenhouse-node"), 2: ("SOIL_BLE_01", "soil-ble-node")}
NODE_OF = {name: nid for nid, (name, _) in DEVICES.items()}
TELE_KEYS = {
    1: ["temp", "humi", "light", "ai_label", "ai_conf", "rssi"],
    2: ["soil_moist", "batt", "rssi"],
}
ATTR_KEYS = ["pump", "fan", "led", "fw_ver"]  # client attribute
SETTERS = {"setPump": "pump", "setFan": "fan", "setLed": "led"}
GETTERS = {"getPump": "pump", "getFan": "fan", "getLed": "led"}
OFFLINE_S = {1: 15, 2: 60}   # khong co goi trong N giay -> coi la offline
ACK_TIMEOUT_S = 3.0          # Sink tu gui lai 3 lan x 300 ms, nen 3 s la du
ACK_ERR = {1: "bad_param", 2: "locked_auto", 3: "node_offline"}


class Gateway:
    def __init__(self, port_url: str, baud: int, dry: bool, history_db: str = "history.db"):
        self.port_url, self.baud, self.dry = port_url, baud, dry
        self.ser = None
        self.ser_lock = threading.Lock()
        self.lock = threading.Lock()          # bao ve cac bien trang thai ben duoi
        self.connected: set[str] = set()      # device da gui v1/gateway/connect
        self.last_attrs: dict[str, dict] = {}
        self.last_seq: dict[int, int] = {}
        self.lost: dict[int, int] = {}        # so goi mat theo node (so lieu cho Ch.4)
        self.last_seen: dict[int, float] = {}
        self.latest: dict[str, dict] = {}     # gia tri moi nhat theo device
        self.mode: dict[str, str] = {"GH_NODE_01": "manual"}
        self.cmd_seq = 0
        self.pending: dict[int, dict] = {}    # seq lenh -> thong tin RPC dang cho ack
        self.mqtt_ok = False
        self.log_path = None                  # --log: ghi telemetry ra CSV de train TinyML

        # History and LLM are add-on services. Failure to initialize either one
        # must not prevent the original Sink JSON receive path from starting.
        self.history = None
        self.assistant = None
        self._active_alerts: set[tuple[int, str]] = set()
        history_candidate = None
        try:
            history_candidate = HistoryStore(history_db)
            self.history = history_candidate
            self._active_alerts = self.history.active_alerts()
            self.assistant = GreenhouseAssistant(self.history, self.snapshot, self.assistant_control)
            print(f"# History SQLite: {self.history.db_path}")
            if not self.assistant.available:
                if self.assistant.import_error:
                    print(f"# Virtual Assistant: Google Gen AI SDK unavailable: {self.assistant.import_error}")
                else:
                    print("# Virtual Assistant: chua cau hinh GEMINI_API_KEY (history van duoc luu)")
            else:
                print(f"# Virtual Assistant: model {self.assistant.model}")
        except Exception as exc:  # optional history/assistant must not break Sink intake
            print(f"# Khong khoi tao duoc history/assistant: {exc}. Gateway van tiep tuc nhan JSON.")
            if history_candidate is not None:
                try:
                    history_candidate.close()
                except Exception:  # noqa: BLE001
                    pass
            self.history = None
            self.assistant = None

        if dry:
            return
        if not TOKEN:
            raise SystemExit("Thieu GW_TOKEN trong file .env")
        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="gh-gateway")
        self.client.username_pw_set(TOKEN)
        self.client.on_connect = self._on_connect
        self.client.on_message = self._on_message
        self.client.on_disconnect = self._on_disconnect
        self.client.reconnect_delay_set(min_delay=1, max_delay=30)
        self.client.connect_async(HOST, PORT, keepalive=60)
        self.client.loop_start()

    # ================= thu du lieu cho TinyML (T05) =================
    LOG_COLS = ["ts", "temp", "humi", "light", "ai_label", "pump", "fan", "led", "mode"]

    def log_row(self, msg: dict) -> None:
        new = not os.path.exists(self.log_path)
        os.makedirs(os.path.dirname(os.path.abspath(self.log_path)), exist_ok=True)
        with open(self.log_path, "a", newline="", encoding="utf-8") as f:
            w = csv.writer(f)
            if new:
                w.writerow(self.LOG_COLS)
            row = [time.strftime("%Y-%m-%d %H:%M:%S")] + [msg.get(k, "") for k in self.LOG_COLS[1:]]
            w.writerow(row)

    # ================= giao dien local (T10) =================
    def snapshot(self) -> dict:
        """Trang thai hien tai cho giao dien local."""
        with self.lock:
            snap = {name: dict(vals) for name, vals in self.latest.items()}
            snap["mode"] = self.mode.get("GH_NODE_01", "manual")
        snap["online"] = self.is_online(1)
        snap["mqtt"] = self.dry or self.mqtt_ok
        return snap

    def ask_assistant(self, message: str) -> str:
        if self.assistant is None:
            raise RuntimeError("History/Assistant service is unavailable. Check Gateway startup log.")
        return self.assistant.ask(message)

    def local_command(self, target, value) -> dict:
        """Lenh tu giao dien local: van chay duoc khi mat Internet."""
        device = "GH_NODE_01"
        if target == "mode":
            if value not in ("auto", "manual"):
                return {"ok": False, "err": "bad_param"}
            with self.lock:
                self.mode[device] = value
            print(f"# [local] che do -> {value}")
            self.send_cmd(device, "mode", 1 if value == "auto" else 0, rpc_id=None)
            return {"ok": True}
        if target not in ("pump", "fan", "led") or not isinstance(value, bool):
            return {"ok": False, "err": "bad_param"}
        if self.mode.get(device, "manual") == "auto":
            return {"ok": False, "err": "locked_auto (chuyen sang MANUAL truoc)"}
        if not self.is_online(1):
            return {"ok": False, "err": "node_offline"}
        print(f"# [local] {target} -> {value}")
        self.send_cmd(device, target, 1 if value else 0, rpc_id=None)
        return {"ok": True}
    def assistant_control(self, target: str, value: bool) -> dict:
        """Execute AI command and wait for Sink ACK."""

        if target not in ("pump", "fan", "led"):
            return {"ok": False, "err": "bad_param"}

        if type(value) is not bool:
            return {"ok": False, "err": "bad_param"}

        device = "GH_NODE_01"

        # 1. Check current mode
        with self.lock:
            current_mode = self.mode.get(device, "manual")

        if current_mode != "manual":
            return {
                "ok": False,
                "err": "locked_auto"
            }

        # 2. Check node availability
        if not self.is_online(1):
            return {
                "ok": False,
                "err": "node_offline"
            }

        # 3. Check Serial connection
        if self.ser is None:
            return {
                "ok": False,
                "err": "serial_disconnected"
            }

        # 4. Create ACK completion event
        completion = {
            "event": threading.Event(),
            "result": None
        }

        # 5. Send command
        seq = self.send_cmd(
            device,
            target,
            1 if value else 0,
            rpc_id=None,
            completion=completion
            )

        if seq is None:
            return completion["result"] or {
                "ok": False,
                "err": "serial_write_failed"
            }

        # 6. Wait for ACK
        if not completion["event"].wait(ACK_TIMEOUT_S + 0.8):
            with self.lock:
                self.pending.pop(seq, None)

            return {
                "ok": False,
                "err": "ack_timeout"
            }

        result = completion["result"] or {
            "ok": False,
            "err": "empty_ack_result"
        }

        if not result.get("ok"):
            return result

        # 7. Return confirmed logical state
        return {
            "ok": True,
            "acknowledged": True,
            "target": target,
            "requested_state": "ON" if value else "OFF",
            "reported_state": result.get(target),
            "physical_output": "disabled_in_current_firmware_config"
        }
    # ================= MQTT =================
    def _on_connect(self, client, userdata, flags, reason_code, properties):
        print(f"# MQTT ket noi {HOST}:{PORT}: {reason_code}")
        self.mqtt_ok = not reason_code.is_failure
        with self.lock:
            self.connected.clear()  # bao lai cac node sau khi ket noi lai
        client.subscribe("v1/gateway/rpc", qos=1)
        client.subscribe("v1/gateway/attributes", qos=1)
        client.subscribe("v1/gateway/attributes/response", qos=1)

    def _on_disconnect(self, *args):
        self.mqtt_ok = False
        print("# MQTT mat ket noi, dang thu lai...")

    def _on_message(self, client, userdata, msg):
        try:
            data = json.loads(msg.payload)
        except json.JSONDecodeError:
            return
        if msg.topic == "v1/gateway/rpc":
            self.on_rpc(data)
        elif msg.topic == "v1/gateway/attributes":
            self.on_shared(data.get("device"), data.get("data", {}))
        elif msg.topic == "v1/gateway/attributes/response" and data.get("value") is not None:
            self.on_shared(data.get("device"), {"mode": data["value"]})

    def publish(self, topic: str, payload) -> None:
        if self.dry:
            print(f"[dry] {topic} {json.dumps(payload)}")
        else:
            self.client.publish(topic, json.dumps(payload), qos=1)

    def rpc_reply(self, device: str, rpc_id, data) -> None:
        if rpc_id is not None:
            self.publish("v1/gateway/rpc", {"device": device, "id": rpc_id, "data": data})
            print(f"-> tra loi RPC {device} id={rpc_id}: {data}")

    # ================= chieu xuong =================
    def is_online(self, node: int) -> bool:
        return time.time() - self.last_seen.get(node, 0) < OFFLINE_S[node]

    def on_shared(self, device, data: dict) -> None:
        mode = data.get("mode")
        if isinstance(mode, bool):  # cong tac tren dashboard gui true/false
            mode = "auto" if mode else "manual"
        if device not in NODE_OF or mode not in ("auto", "manual"):
            return
        with self.lock:
            self.mode[device] = mode
        print(f"# {device}: che do -> {mode}")
        self.send_cmd(device, "mode", 1 if mode == "auto" else 0, rpc_id=None)

    def on_rpc(self, data: dict) -> None:
        device = data.get("device")
        req = data.get("data", {})
        rpc_id, method, params = req.get("id"), req.get("method"), req.get("params")
        print(f"<- RPC {device} {method} {params}")
        if device not in NODE_OF:
            return

        if method in GETTERS:
            with self.lock:
                value = bool(self.latest.get(device, {}).get(GETTERS[method], False))
            self.rpc_reply(device, rpc_id, value)
            return

        if method == "getStatus":
            with self.lock:
                status = dict(self.latest.get(device, {}))
                status["mode"] = self.mode.get(device, "manual")
            status["online"] = self.is_online(NODE_OF[device])
            self.rpc_reply(device, rpc_id, status)
            return

        if method in SETTERS:
            # params: true/false (widget Switch) hoac {"value": true, "by": "rule"} (RuleChain)
            if isinstance(params, dict):
                value, by = params.get("value"), params.get("by", "user")
            else:
                value, by = params, "user"
            if isinstance(value, str):
                value = value.strip().lower() == "true"
            if not isinstance(value, bool):
                self.rpc_reply(device, rpc_id, {"ok": False, "err": "bad_param"})
                return
            mode = self.mode.get(device, "manual")
            if mode == "auto" and by != "rule":
                self.rpc_reply(device, rpc_id, {"ok": False, "err": "locked_auto"})
                return
            if mode == "manual" and by == "rule":
                self.rpc_reply(device, rpc_id, {"ok": False, "err": "locked_manual"})
                return
            if not self.is_online(NODE_OF[device]):
                self.rpc_reply(device, rpc_id, {"ok": False, "err": "node_offline"})
                return
            self.send_cmd(device, SETTERS[method], 1 if value else 0, rpc_id)
            return

        self.rpc_reply(device, rpc_id, {"ok": False, "err": "bad_param"})

    def send_cmd(self, device, target, value, rpc_id, completion=None):

        with self.lock:
            self.cmd_seq = (self.cmd_seq + 1) % 65536
            seq = self.cmd_seq

            self.pending[seq] = {
                "device": device,
                "rpc_id": rpc_id,
                "target": target,
                "t": time.time(),
                "completion": completion
            }

        line = json.dumps({
            "t": "cmd",
            "node": NODE_OF[device],
            "seq": seq,
            "target": target,
            "value": value
        }, separators=(",", ":"))

        print(f"-> {line}")

        if not self.write_line(line):

            with self.lock:
                self.pending.pop(seq, None)

            result = {
                "ok": False,
                "err": "serial_write_failed"
            }

            if completion is not None:
                completion["result"] = result
                completion["event"].set()
            else:
                self.rpc_reply(device, rpc_id, result)

            return None

        return seq

    def write_line(self, line: str) -> bool:

        with self.ser_lock:

            if self.ser is None:
                print("# Chua co ket noi Serial")
                return False

            try:
                self.ser.write((line + "\n").encode())
                return True

            except Exception as e:
                print(f"# Loi ghi Serial: {e}")
                return False

    def on_ack(self, msg: dict) -> None:

        node = msg.get("node")

        if node in DEVICES:
            self.update_state(
                node,
                msg,
                source="sink_ack"
            )

        with self.lock:
            p = self.pending.pop(msg.get("ack_seq"), None)

        if p is None:
            return

        status = msg.get("status", 1)

        if status == 0:
            data = {"ok": True}

            if p["target"] in msg:
                data[p["target"]] = msg[p["target"]]

        else:
            data = {
                "ok": False,
                "err": ACK_ERR.get(status, "bad_param")
            }

        completion = p.get("completion")

        if completion is not None:

            if status == 0:
                data["acknowledged"] = True

            completion["result"] = data
            completion["event"].set()

        else:
            self.rpc_reply(
                p["device"],
                p["rpc_id"],
                data
            )

    # ================= chieu len =================
    def ensure_connected(self, name: str, profile: str) -> None:
        with self.lock:
            if name in self.connected:
                return
            self.connected.add(name)
        self.publish("v1/gateway/connect", {"device": name, "type": profile})
        if name in self.mode:  # hoi CoreIOT gia tri 'mode' hien tai
            self.publish("v1/gateway/attributes/request",
                         {"id": 1, "device": name, "client": False, "key": "mode"})

    @staticmethod
    def _state_label(value):
        if isinstance(value, bool):
            return "ON" if value else "OFF"
        if value in (0, 1):
            return "ON" if value == 1 else "OFF"
        return str(value)

    def update_state(self, node: int, msg: dict, source: str = "sink_telemetry") -> None:
        name, profile = DEVICES[node]
        self.ensure_connected(name, profile)
        attrs = {k: msg[k] for k in ATTR_KEYS if k in msg}
        transitions = []
        with self.lock:
            self.latest.setdefault(name, {}).update(attrs)
            previous = dict(self.last_attrs.get(name, {}))
            changed = bool(attrs) and any(k not in previous or previous[k] != v for k, v in attrs.items())
            if changed:
                merged = dict(previous)
                merged.update(attrs)
                self.last_attrs[name] = merged
                for key in ("pump", "fan", "led"):
                    if key in attrs and (key not in previous or previous[key] != attrs[key]):
                        old_state = self._state_label(previous[key]) if key in previous else "UNKNOWN"
                        new_state = self._state_label(attrs[key])
                        transitions.append((key, old_state, new_state))
        # Database writes are queued by HistoryStore and never block Serial reading.
        if self.history:
            for device, old_state, new_state in transitions:
                self.history.record_device_state(
                    device, old_state, new_state, source,
                    {"node": node, "device_name": name},
                )
        if changed:
            self.publish("v1/gateway/attributes", {name: attrs})

    def on_tele(self, msg: dict) -> None:
        node = msg.get("node")
        if node not in DEVICES:
            print(f"# Bo qua node la: {node}")
            return
        name, profile = DEVICES[node]

        seq = msg.get("seq")
        prev = self.last_seq.get(node)
        if prev is not None and seq is not None:
            if seq == prev:
                return  # goi trung
            gap = (seq - prev) % 65536 - 1
            if gap > 0:
                self.lost[node] = self.lost.get(node, 0) + gap
                print(f"# {name}: mat {gap} goi (tong {self.lost[node]})")
        self.last_seq[node] = seq
        self.last_seen[node] = time.time()

        # Persist the already-parsed Sink message asynchronously. This is
        # deliberately downstream of JSON parsing/node validation.
        if self.history:
            try:
                self.history.record_telemetry(msg)
                self._refresh_history_alerts(node, msg)
            except Exception as exc:  # never let history errors interrupt telemetry forwarding
                print(f"# History enqueue/alert error (ignored; telemetry forwarding continues): {exc}")

        self.ensure_connected(name, profile)
        values = {k: msg[k] for k in TELE_KEYS[node] if k in msg}
        # RuleChain dieu khien GH_NODE_01 can soil_moist cung message voi
        # temp/humi/light. Soil BLE van duoc publish rieng cho SOIL_BLE_01,
        # nhung copy gia tri moi nhat vao telemetry greenhouse de RuleChain
        # khong phai join hai device trong ThingsBoard.
        if node == 1:
            with self.lock:
                soil = self.latest.get("SOIL_BLE_01", {}).get("soil_moist")
            if soil is not None:
                values["soil_moist"] = soil
        with self.lock:
            self.latest.setdefault(name, {}).update(values)
        self.publish("v1/gateway/telemetry",
                     {name: [{"ts": int(time.time() * 1000), "values": values}]})
        if self.log_path and node == 1:
            self.log_row(msg)
        self.update_state(node, msg, source="sink_telemetry")
        print(f"-> {name} {values}")

    @staticmethod
    def _number_or_none(value):
        try:
            return None if value is None else float(value)
        except (TypeError, ValueError):
            return None

    def _refresh_history_alerts(self, node: int, msg: dict) -> None:
        """Record alert start/clear edges using the existing RuleChain thresholds."""
        if not self.history:
            return
        # A new valid packet also resolves a previously recorded offline alert.
        offline_key = (node, "node_offline")
        if offline_key in self._active_alerts:
            self._active_alerts.remove(offline_key)
            self.history.resolve_alert(node, "node_offline")
        conditions = {}
        if node == 1:
            temp, humi = self._number_or_none(msg.get("temp")), self._number_or_none(msg.get("humi"))
            if temp is not None and humi is not None:
                conditions["hot_dry"] = (temp >= 34 and humi < 50,
                                          "warning", "Nhiet do >= 34 C va do am khong khi < 50%")
            ai_label, ai_conf = msg.get("ai_label"), self._number_or_none(msg.get("ai_conf"))
            if ai_label is not None:
                conditions["ai_warming"] = (ai_label == "warming" and (ai_conf is None or ai_conf >= 0.70),
                                             "warning", "TinyML du bao xu huong warming")
            light = self._number_or_none(msg.get("light"))
            if light is not None:
                conditions["low_light"] = (light < 20, "info", "Do sang < 20%")
        elif node == 2:
            soil = self._number_or_none(msg.get("soil_moist"))
            if soil is not None:
                conditions["soil_dry"] = (soil < 30, "warning", "Do am dat < 30%")

        for alert_type, (active, severity, message) in conditions.items():
            key = (node, alert_type)
            if active and key not in self._active_alerts:
                self._active_alerts.add(key)
                self.history.trigger_alert(
                    node, alert_type, severity, message,
                    {k: msg.get(k) for k in ("temp", "humi", "light", "soil_moist", "ai_label", "ai_conf") if k in msg},
                )
            elif not active and key in self._active_alerts:
                self._active_alerts.remove(key)
                self.history.resolve_alert(node, alert_type)

    def handle_line(self, line: str) -> None:
        line = line.strip()
        if not line or line.startswith("#"):
            return
        try:
            msg = json.loads(line)
        except json.JSONDecodeError:
            print(f"# Dong khong phai JSON: {line[:80]}")
            return
        if not isinstance(msg, dict):
            print("# Bo qua JSON khong phai object")
            return
        t = msg.get("t")
        if t == "hello":
            print(f"# Sink khoi dong, fw {msg.get('fw_ver')}")
        elif t in ("tele", "ble"):
            self.on_tele(msg)
        elif t == "ack":
            self.on_ack(msg)

    # ================= dinh ky =================
    def periodic(self) -> None:
        now = time.time()
        with self.lock:
            expired = [s for s, p in self.pending.items() if now - p["t"] > ACK_TIMEOUT_S]
            expired_p = [self.pending.pop(s) for s in expired]
        for p in expired_p:

            print(f"# Het thoi gian cho ack: {p['target']}")

            timeout_result = {
                "ok": False,
                "err": "ack_timeout"
            }

            completion = p.get("completion")

            if completion is not None:

                completion["result"] = timeout_result
                completion["event"].set()

            else:
                self.rpc_reply(
                    p["device"],
                    p["rpc_id"],
                    {"ok": False, "err": "node_offline"}
                )
        for node, (name, _) in DEVICES.items():
            if node in self.last_seen and not self.is_online(node):
                with self.lock:
                    was = name in self.connected
                    self.connected.discard(name)
                if was:
                    print(f"# {name} offline")
                    self.publish("v1/gateway/disconnect", {"device": name})
                    if self.history:
                        key = (node, "node_offline")
                        if key not in self._active_alerts:
                            self._active_alerts.add(key)
                            self.history.trigger_alert(
                                node, "node_offline", "warning",
                                f"{name} khong gui du lieu trong {OFFLINE_S[node]} giay",
                                {"device_name": name, "offline_after_seconds": OFFLINE_S[node]},
                            )

    # ================= vong lap chinh =================
    def open_port(self):
        while True:
            try:
                s = serial.serial_for_url(self.port_url, baudrate=self.baud, timeout=0.5)
                print(f"# Da mo {self.port_url}")
                return s
            except Exception as e:  # noqa: BLE001
                print(f"# Khong mo duoc {self.port_url}: {e}. Thu lai sau 2 s")
                time.sleep(2)

    def run(self) -> None:
        buf = b""
        while True:
            if self.ser is None:
                port = self.open_port()
                with self.ser_lock:
                    self.ser = port
                buf = b""
            try:
                data = self.ser.read(self.ser.in_waiting or 1)
            except Exception as e:  # noqa: BLE001
                print(f"# Mat ket noi Sink: {e}")
                with self.ser_lock:
                    try:
                        self.ser.close()
                    except Exception:  # noqa: BLE001
                        pass
                    self.ser = None
                time.sleep(2)
                continue
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                self.handle_line(raw.decode("utf-8", errors="replace"))
            self.periodic()


def main() -> None:
    ap = argparse.ArgumentParser(description="Gateway nha kinh <-> CoreIOT")
    ap.add_argument("--port", default="socket://127.0.0.1:7777",
                    help="COM5 cho Sink that, hoac socket://127.0.0.1:7777 cho fake_sink")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--dry", action="store_true", help="Chi in ra, khong gui MQTT")
    ap.add_argument("--ui-port", type=int, default=8080, help="Cong giao dien local, 0 = tat")
    ap.add_argument("--log", help="Ghi telemetry Node nha kinh ra CSV, vd ../ml/data/greenhouse.csv")
    ap.add_argument("--history-db", default="history.db", help="SQLite history database (default: history.db)")
    args = ap.parse_args()
    gw = Gateway(args.port, args.baud, args.dry, history_db=args.history_db)
    if args.log:
        gw.log_path = args.log
        print(f"# Ghi du lieu vao {args.log}")
    if args.ui_port:
        from local_ui import start_local_ui
        start_local_ui(gw, args.ui_port)
    try:
        gw.run()
    except KeyboardInterrupt:
        print(f"# Dung. Goi mat theo node: {gw.lost}")
    finally:
        if gw.history:
            gw.history.close()


if __name__ == "__main__":
    main()
