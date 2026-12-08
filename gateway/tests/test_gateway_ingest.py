"""Regression test: adding history must not change the Sink JSON line parser."""
import json
import sys
import tempfile
import time
import types
import os
import unittest
from unittest.mock import patch
from pathlib import Path

# The test exercises Gateway in --dry mode, so provide minimal stubs for the
# deployment-only MQTT and Serial dependencies when they are not installed.
paho = types.ModuleType("paho")
paho_mqtt = types.ModuleType("paho.mqtt")
paho_client = types.ModuleType("paho.mqtt.client")
paho_client.Client = object
paho_client.CallbackAPIVersion = types.SimpleNamespace(VERSION2=2)
paho.mqtt = paho_mqtt
paho_mqtt.client = paho_client
sys.modules.setdefault("paho", paho)
sys.modules.setdefault("paho.mqtt", paho_mqtt)
sys.modules.setdefault("paho.mqtt.client", paho_client)
serial = types.ModuleType("serial")
serial.serial_for_url = lambda *args, **kwargs: None
sys.modules.setdefault("serial", serial)

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from gateway import Gateway  # noqa: E402


class GatewayIngestTests(unittest.TestCase):
    def test_gemini_sdk_failure_does_not_break_sink_json_ingest(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            with patch.dict(os.environ, {"GEMINI_API_KEY": "test-key"}):
                with patch.dict(sys.modules, {"google": None, "google.genai": None, "google.genai.types": None}):
                    gw = Gateway("unused", 115200, dry=True, history_db=str(Path(temp_dir) / "history.db"))
            try:
                self.assertIsNotNone(gw.assistant)
                self.assertIsNotNone(gw.assistant.import_error)
                gw.handle_line(json.dumps({
                    "t": "tele", "node": 1, "seq": 1, "temp": 28.5, "humi": 60.0,
                    "light": 40, "ai_label": "stable", "ai_conf": 0.8,
                    "pump": False, "fan": False, "led": False,
                }))
                gw.history.flush()
                self.assertEqual(gw.snapshot()["GH_NODE_01"]["temp"], 28.5)
            finally:
                gw.history.close()

    def test_tele_ble_ack_json_still_parses_and_updates_snapshot(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            gw = Gateway("unused", 115200, dry=True, history_db=str(Path(temp_dir) / "history.db"))
            published = []
            gw.publish = lambda topic, payload: published.append((topic, payload))
            try:
                lines = [
                    {"t": "hello", "fw_ver": "test"},
                    {"t": "tele", "node": 1, "seq": 1, "temp": 35.0, "humi": 45.0,
                     "light": 15, "ai_label": "warming", "ai_conf": 0.9,
                     "pump": False, "fan": False, "led": False},
                    {"t": "ble", "node": 2, "seq": 1, "soil_moist": 25, "batt": 3.7},
                    {"t": "tele", "node": 1, "seq": 2, "temp": 34.0, "humi": 48.0,
                     "light": 25, "ai_label": "warming", "ai_conf": 0.8,
                     "pump": True, "fan": False, "led": False},
                    {"t": "ack", "node": 1, "ack_seq": 999, "status": 0,
                     "pump": True, "fan": True, "led": False},
                    {"t": "tele", "node": 1, "seq": 3, "temp": 30.0, "humi": 65.0,
                     "light": 40, "ai_label": "stable", "ai_conf": 0.8,
                     "pump": False, "fan": False, "led": False},
                ]
                for message in lines:
                    gw.handle_line(json.dumps(message))

                # Simulate the existing online/offline timeout path, then a reconnect.
                gw.connected.add("GH_NODE_01")
                gw.last_seen[1] = time.time() - 20
                gw.periodic()
                gw.handle_line(json.dumps({
                    "t": "tele", "node": 1, "seq": 4, "temp": 29.0, "humi": 60.0,
                    "light": 40, "ai_label": "stable", "ai_conf": 0.8,
                    "pump": False, "fan": False, "led": False,
                }))

                gw.history.flush()
                snapshot = gw.snapshot()
                self.assertEqual(snapshot["GH_NODE_01"]["temp"], 29.0)
                self.assertEqual(snapshot["SOIL_BLE_01"]["soil_moist"], 25)
                self.assertTrue(any(topic == "v1/gateway/telemetry" for topic, _ in published))
                self.assertTrue(any(topic == "v1/gateway/attributes" for topic, _ in published))
                today = __import__("datetime").date.today().isoformat()
                self.assertEqual(gw.history.irrigation_summary(today, today)["total_cycles"], 1)
                alerts = gw.history.alert_history(today, today)["alerts"]
                offline = [alert for alert in alerts if alert["alert_type"] == "node_offline"]
                self.assertTrue(offline)
                self.assertIsNotNone(offline[-1]["resolved_at"])
            finally:
                gw.history.close()


if __name__ == "__main__":
    unittest.main()
