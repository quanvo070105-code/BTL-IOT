import json
import sys
import unittest
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from local_ui import start_local_ui  # noqa: E402


class FakeHistory:
    def daily_summary(self, day):
        return {"date": day, "greenhouse": {"samples": 2}}

    def irrigation_summary(self, start, end):
        return {"start_date": start, "end_date": end, "total_cycles": 3}


class FakeGateway:
    history = FakeHistory()

    def snapshot(self):
        return {"GH_NODE_01": {"temp": 30.0}, "online": True}

    def local_command(self, target, value):
        return {"ok": True, "target": target, "value": value}

    def ask_assistant(self, message):
        return "Da nhan cau hoi: " + message


class LocalUITests(unittest.TestCase):
    def test_existing_and_new_routes(self):
        server = start_local_ui(FakeGateway(), 0)
        base = f"http://127.0.0.1:{server.server_address[1]}"
        try:
            with urllib.request.urlopen(base + "/", timeout=2) as response:
                page = response.read().decode("utf-8")
                self.assertIn("Trợ lý ảo nhà kính", page)
            with urllib.request.urlopen(base + "/api/status", timeout=2) as response:
                self.assertTrue(json.loads(response.read())["online"])
            with urllib.request.urlopen(base + "/api/history/summary?date=2026-12-07", timeout=2) as response:
                self.assertEqual(json.loads(response.read())["result"]["date"], "2026-12-07")
            request = urllib.request.Request(
                base + "/api/chat", data=json.dumps({"message": "Xin chao"}).encode(),
                headers={"Content-Type": "application/json"}, method="POST",
            )
            with urllib.request.urlopen(request, timeout=2) as response:
                self.assertIn("Xin chao", json.loads(response.read())["answer"])
            request = urllib.request.Request(
                base + "/api/cmd", data=json.dumps({"target": "pump", "value": True}).encode(),
                headers={"Content-Type": "application/json"}, method="POST",
            )
            with urllib.request.urlopen(request, timeout=2) as response:
                self.assertTrue(json.loads(response.read())["ok"])
        finally:
            server.shutdown()
            server.server_close()


if __name__ == "__main__":
    unittest.main()
