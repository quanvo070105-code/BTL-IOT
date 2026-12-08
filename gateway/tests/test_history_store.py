import tempfile
import unittest
from datetime import date
from pathlib import Path

from history_store import HistoryStore


class HistoryStoreTests(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.store = HistoryStore(Path(self.temp_dir.name) / "test.db")
        self.today = date.today().isoformat()

    def tearDown(self):
        self.store.close()
        self.temp_dir.cleanup()

    def test_telemetry_alerts_and_pump_cycles(self):
        self.store.record_telemetry({
            "t": "tele", "node": 1, "seq": 1, "temp": 35.2,
            "humi": 45.0, "light": 15, "ai_label": "warming", "ai_conf": 0.9,
        })
        self.store.record_telemetry({"t": "ble", "node": 2, "seq": 2, "soil_moist": 25})
        self.store.record_device_state("pump", "UNKNOWN", "OFF", "sink_telemetry")
        self.store.record_device_state("pump", "OFF", "ON", "sink_ack")
        self.store.record_device_state("pump", "ON", "OFF", "sink_telemetry")
        self.store.trigger_alert(1, "hot_dry", "warning", "hot and dry")
        self.store.resolve_alert(1, "hot_dry")
        self.store.flush()

        summary = self.store.daily_summary(self.today)
        self.assertEqual(summary["greenhouse"]["samples"], 1)
        self.assertEqual(summary["soil"]["samples"], 1)
        self.assertEqual(summary["irrigation_cycles"], 1)
        self.assertEqual(summary["ai_labels"]["warming"], 1)

        irrigation = self.store.irrigation_summary(self.today, self.today)
        self.assertEqual(irrigation["total_cycles"], 1)
        runtime = self.store.device_runtime("pump", self.today, self.today)
        self.assertGreaterEqual(runtime["total_seconds"], 0)
        self.assertEqual(irrigation["highest_day"]["date"], self.today)

        alerts = self.store.alert_history(self.today, self.today)
        self.assertEqual(alerts["count"], 1)
        self.assertIsNotNone(alerts["alerts"][0]["resolved_at"])

    def test_date_range_validation(self):
        with self.assertRaises(ValueError):
            self.store.irrigation_summary("2026-12-08", "2026-12-07")
        with self.assertRaises(ValueError):
            self.store.daily_summary("not-a-date")


if __name__ == "__main__":
    unittest.main()
