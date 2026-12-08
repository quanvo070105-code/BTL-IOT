"""Non-blocking SQLite history store for the Smart Greenhouse Gateway.

The Serial receive path only enqueues small Python dictionaries. A dedicated
writer thread performs SQLite I/O so history logging cannot stall JSON intake.
All timestamps are stored in the Gateway machine's local timezone (ISO-8601
with UTC offset), which makes date-based questions use the same local day that
operators see on the dashboard.
"""
from __future__ import annotations

import json
import queue
import sqlite3
import threading
from contextlib import contextmanager
from datetime import date, datetime, time as datetime_time, timedelta
from pathlib import Path
from typing import Any


class HistoryStore:
    def __init__(self, db_path: str | Path, queue_size: int = 5000):
        self.db_path = Path(db_path).expanduser().resolve()
        self.db_path.parent.mkdir(parents=True, exist_ok=True)
        self._queue: queue.Queue[tuple[str, tuple[Any, ...]] | None] = queue.Queue(maxsize=queue_size)
        self._closed = False
        self._dropped_writes = 0
        self._drop_lock = threading.Lock()
        self._init_db()
        self._writer = threading.Thread(target=self._writer_loop, name="history-writer", daemon=True)
        self._writer.start()

    def _connect(self) -> sqlite3.Connection:
        conn = sqlite3.connect(str(self.db_path), timeout=10)
        conn.row_factory = sqlite3.Row
        conn.execute("PRAGMA busy_timeout=10000")
        return conn

    @contextmanager
    def _db(self):
        conn = self._connect()
        try:
            yield conn
            conn.commit()
        except Exception:
            conn.rollback()
            raise
        finally:
            conn.close()

    def _init_db(self) -> None:
        with self._db() as conn:
            conn.execute("PRAGMA journal_mode=WAL")
            conn.executescript(
                """
                CREATE TABLE IF NOT EXISTS telemetry_history (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    ts TEXT NOT NULL,
                    node_id INTEGER NOT NULL,
                    seq INTEGER,
                    temperature REAL,
                    humidity REAL,
                    light REAL,
                    soil_moisture REAL,
                    ai_label TEXT,
                    ai_conf REAL,
                    battery REAL,
                    rssi REAL,
                    raw_json TEXT NOT NULL
                );
                CREATE INDEX IF NOT EXISTS idx_telemetry_ts ON telemetry_history(ts);
                CREATE INDEX IF NOT EXISTS idx_telemetry_node_ts ON telemetry_history(node_id, ts);

                CREATE TABLE IF NOT EXISTS device_events (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    ts TEXT NOT NULL,
                    device TEXT NOT NULL,
                    old_state TEXT NOT NULL,
                    new_state TEXT NOT NULL,
                    source TEXT NOT NULL,
                    details_json TEXT NOT NULL DEFAULT '{}'
                );
                CREATE INDEX IF NOT EXISTS idx_device_events_ts ON device_events(ts);
                CREATE INDEX IF NOT EXISTS idx_device_events_device_ts ON device_events(device, ts);

                CREATE TABLE IF NOT EXISTS alerts (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    node_id INTEGER NOT NULL,
                    alert_type TEXT NOT NULL,
                    severity TEXT NOT NULL,
                    message TEXT NOT NULL,
                    started_at TEXT NOT NULL,
                    resolved_at TEXT,
                    details_json TEXT NOT NULL DEFAULT '{}'
                );
                CREATE INDEX IF NOT EXISTS idx_alerts_started ON alerts(started_at);
                CREATE INDEX IF NOT EXISTS idx_alerts_type_active ON alerts(node_id, alert_type, resolved_at);
                """
            )

    @staticmethod
    def now_local() -> str:
        return datetime.now().astimezone().isoformat(timespec="microseconds")

    def _enqueue(self, operation: str, values: tuple[Any, ...]) -> None:
        if self._closed:
            return
        try:
            self._queue.put_nowait((operation, values))
        except queue.Full:
            with self._drop_lock:
                self._dropped_writes += 1
                dropped = self._dropped_writes
            if dropped == 1 or dropped % 100 == 0:
                print(f"# History queue full: dropped {dropped} history writes (Serial input continues)")

    def record_telemetry(self, msg: dict[str, Any]) -> None:
        node_id = msg.get("node")
        if node_id not in (1, 2):
            return
        # Copy only known scalar fields; preserve the original parsed message for diagnosis.
        values = (
            self.now_local(), int(node_id), msg.get("seq"),
            msg.get("temp"), msg.get("humi"), msg.get("light"),
            msg.get("soil_moist"), msg.get("ai_label"), msg.get("ai_conf"),
            msg.get("batt"), msg.get("rssi"),
            json.dumps(msg, ensure_ascii=False, separators=(",", ":"), default=str),
        )
        self._enqueue("telemetry", values)

    def record_device_state(
        self,
        device: str,
        old_state: str,
        new_state: str,
        source: str,
        details: dict[str, Any] | None = None,
    ) -> None:
        self._enqueue(
            "device_event",
            (self.now_local(), device, old_state, new_state, source,
             json.dumps(details or {}, ensure_ascii=False, separators=(",", ":"), default=str)),
        )

    def trigger_alert(
        self,
        node_id: int,
        alert_type: str,
        severity: str,
        message: str,
        details: dict[str, Any] | None = None,
    ) -> None:
        self._enqueue(
            "alert_trigger",
            (int(node_id), alert_type, severity, message, self.now_local(),
             json.dumps(details or {}, ensure_ascii=False, separators=(",", ":"), default=str)),
        )

    def resolve_alert(self, node_id: int, alert_type: str) -> None:
        self._enqueue("alert_resolve", (self.now_local(), int(node_id), alert_type))

    def active_alerts(self) -> set[tuple[int, str]]:
        self.flush()
        with self._db() as conn:
            rows = conn.execute(
                "SELECT DISTINCT node_id, alert_type FROM alerts WHERE resolved_at IS NULL"
            ).fetchall()
        return {(int(row["node_id"]), str(row["alert_type"])) for row in rows}

    def _writer_loop(self) -> None:
        conn = self._connect()
        try:
            while True:
                item = self._queue.get()
                try:
                    if item is None:
                        return
                    operation, values = item
                    if operation == "telemetry":
                        conn.execute(
                            """INSERT INTO telemetry_history
                            (ts,node_id,seq,temperature,humidity,light,soil_moisture,ai_label,ai_conf,battery,rssi,raw_json)
                            VALUES (?,?,?,?,?,?,?,?,?,?,?,?)""", values,
                        )
                    elif operation == "device_event":
                        conn.execute(
                            """INSERT INTO device_events
                            (ts,device,old_state,new_state,source,details_json)
                            VALUES (?,?,?,?,?,?)""", values,
                        )
                    elif operation == "alert_trigger":
                        conn.execute(
                            """INSERT INTO alerts
                            (node_id,alert_type,severity,message,started_at,details_json)
                            SELECT ?,?,?,?,?,?
                            WHERE NOT EXISTS (
                                SELECT 1 FROM alerts WHERE node_id=? AND alert_type=? AND resolved_at IS NULL
                            )""", values + (values[0], values[1]),
                        )
                    elif operation == "alert_resolve":
                        conn.execute(
                            """UPDATE alerts SET resolved_at=?
                            WHERE node_id=? AND alert_type=? AND resolved_at IS NULL""", values,
                        )
                    conn.commit()
                except Exception as exc:  # history faults must never kill the Serial reader
                    conn.rollback()
                    print(f"# History write error (ignored; Gateway keeps receiving JSON): {exc}")
                finally:
                    self._queue.task_done()
        finally:
            conn.close()

    def flush(self) -> None:
        """Wait until all queued history writes have completed."""
        if not self._closed:
            self._queue.join()

    @staticmethod
    def _check_date(value: str, field: str) -> date:
        try:
            return date.fromisoformat(value)
        except (TypeError, ValueError) as exc:
            raise ValueError(f"{field} must use YYYY-MM-DD") from exc

    @classmethod
    def _date_range(cls, start_date: str, end_date: str) -> tuple[str, str, date, date]:
        start = cls._check_date(start_date, "start_date")
        end = cls._check_date(end_date, "end_date")
        if end < start:
            raise ValueError("end_date must be on or after start_date")
        if (end - start).days > 366:
            raise ValueError("Date range is limited to 367 days per query")
        # ISO local time; offset is appended to stored timestamps.
        start_ts = datetime.combine(start, datetime_time.min).astimezone().isoformat(timespec="microseconds")
        end_ts = datetime.combine(end + timedelta(days=1), datetime_time.min).astimezone().isoformat(timespec="microseconds")
        return start_ts, end_ts, start, end

    def daily_summary(self, day: str) -> dict[str, Any]:
        d = self._check_date(day, "date")
        start_ts, end_ts, _, _ = self._date_range(day, day)
        self.flush()
        with self._db() as conn:
            gh = conn.execute(
                """SELECT COUNT(*) AS samples,
                AVG(temperature) AS temp_avg, MIN(temperature) AS temp_min, MAX(temperature) AS temp_max,
                AVG(humidity) AS humi_avg, MIN(humidity) AS humi_min, MAX(humidity) AS humi_max,
                AVG(light) AS light_avg, MIN(light) AS light_min, MAX(light) AS light_max
                FROM telemetry_history WHERE node_id=1 AND ts>=? AND ts<?""", (start_ts, end_ts),
            ).fetchone()
            soil = conn.execute(
                """SELECT COUNT(*) AS samples, AVG(soil_moisture) AS soil_avg,
                MIN(soil_moisture) AS soil_min, MAX(soil_moisture) AS soil_max
                FROM telemetry_history WHERE node_id=2 AND ts>=? AND ts<?""", (start_ts, end_ts),
            ).fetchone()
            ai_rows = conn.execute(
                """SELECT ai_label, COUNT(*) AS count FROM telemetry_history
                WHERE node_id=1 AND ts>=? AND ts<? AND ai_label IS NOT NULL GROUP BY ai_label""", (start_ts, end_ts),
            ).fetchall()
            pump_starts = conn.execute(
                """SELECT COUNT(*) FROM device_events WHERE device='pump'
                AND old_state='OFF' AND new_state='ON' AND ts>=? AND ts<?""", (start_ts, end_ts),
            ).fetchone()[0]
            alert_count = conn.execute(
                "SELECT COUNT(*) FROM alerts WHERE started_at>=? AND started_at<?", (start_ts, end_ts),
            ).fetchone()[0]
        return {
            "date": d.isoformat(),
            "greenhouse": dict(gh),
            "soil": dict(soil),
            "ai_labels": {str(row["ai_label"]): int(row["count"]) for row in ai_rows},
            "irrigation_cycles": int(pump_starts),
            "alerts_started": int(alert_count),
            "data_note": "Statistics use records collected by this Gateway after history logging was enabled.",
        }

    def irrigation_summary(self, start_date: str, end_date: str) -> dict[str, Any]:
        start_ts, end_ts, start, end = self._date_range(start_date, end_date)
        self.flush()
        with self._db() as conn:
            rows = conn.execute(
                """SELECT ts FROM device_events WHERE device='pump' AND old_state='OFF'
                AND new_state='ON' AND ts>=? AND ts<? ORDER BY ts""", (start_ts, end_ts),
            ).fetchall()
            grouped: dict[str, int] = {}
            for row in rows:
                day = str(row["ts"])[:10]
                grouped[day] = grouped.get(day, 0) + 1
            total = sum(grouped.values())
        all_days = []
        cursor = start
        while cursor <= end:
            key = cursor.isoformat()
            all_days.append({"date": key, "cycles": grouped.get(key, 0)})
            cursor += timedelta(days=1)
        top = max(all_days, key=lambda item: item["cycles"], default=None)
        return {
            "start_date": start.isoformat(), "end_date": end.isoformat(),
            "total_cycles": total, "by_day": all_days,
            "highest_day": top if top and top["cycles"] > 0 else None,
            "count_definition": "One irrigation cycle is counted only on a confirmed OFF -> ON device-state transition.",
        }

    def device_events(self, device: str, start_date: str, end_date: str) -> dict[str, Any]:
        device = device.strip().lower()
        if device not in {"pump", "fan", "led"}:
            raise ValueError("device must be pump, fan, or led")
        start_ts, end_ts, start, end = self._date_range(start_date, end_date)
        self.flush()
        with self._db() as conn:
            rows = conn.execute(
                """SELECT ts,device,old_state,new_state,source,details_json
                FROM device_events WHERE device=? AND ts>=? AND ts<? ORDER BY ts""",
                (device, start_ts, end_ts),
            ).fetchall()
        events = []
        for row in rows:
            item = dict(row)
            item["details"] = json.loads(item.pop("details_json") or "{}")
            events.append(item)
        starts = sum(1 for event in events if event["old_state"] == "OFF" and event["new_state"] == "ON")
        return {
            "device": device, "start_date": start.isoformat(), "end_date": end.isoformat(),
            "event_count": len(events), "on_cycles": starts, "events": events,
        }

    def device_runtime(self, device: str, start_date: str, end_date: str) -> dict[str, Any]:
        """Estimate ON duration from observed state transitions, split by local day."""
        device = device.strip().lower()
        if device not in {"pump", "fan", "led"}:
            raise ValueError("device must be pump, fan, or led")
        start_ts, end_ts, start, end = self._date_range(start_date, end_date)
        self.flush()
        with self._db() as conn:
            prior = conn.execute(
                """SELECT ts,new_state FROM device_events WHERE device=? AND ts<?
                ORDER BY ts DESC,id DESC LIMIT 1""", (device, start_ts),
            ).fetchone()
            rows = conn.execute(
                """SELECT ts,new_state FROM device_events WHERE device=? AND ts>=? AND ts<?
                ORDER BY ts,id""", (device, start_ts, end_ts),
            ).fetchall()

        window_start = datetime.fromisoformat(start_ts)
        window_end = datetime.fromisoformat(end_ts)
        now = datetime.now().astimezone()
        window_end = min(window_end, now)
        seconds_by_day: dict[str, float] = {}
        active = bool(prior and prior["new_state"] == "ON")
        on_since = window_start if active else None

        def add_interval(interval_start: datetime | None, interval_end: datetime) -> None:
            if interval_start is None or interval_end <= interval_start:
                return
            cursor = interval_start
            while cursor < interval_end:
                next_midnight = datetime.combine(cursor.date() + timedelta(days=1), datetime_time.min).astimezone()
                segment_end = min(interval_end, next_midnight)
                key = cursor.date().isoformat()
                seconds_by_day[key] = seconds_by_day.get(key, 0.0) + (segment_end - cursor).total_seconds()
                cursor = segment_end

        for row in rows:
            event_time = datetime.fromisoformat(str(row["ts"]))
            new_state = row["new_state"]
            if new_state == "ON" and not active:
                active = True
                on_since = max(event_time, window_start)
            elif new_state == "OFF" and active:
                add_interval(on_since, min(event_time, window_end))
                active = False
                on_since = None
        if active:
            add_interval(on_since, window_end)

        all_days = []
        cursor = start
        while cursor <= end:
            key = cursor.isoformat()
            seconds = round(seconds_by_day.get(key, 0.0), 1)
            all_days.append({"date": key, "seconds": seconds, "minutes": round(seconds / 60.0, 2)})
            cursor += timedelta(days=1)
        total_seconds = round(sum(item["seconds"] for item in all_days), 1)
        return {
            "device": device, "start_date": start.isoformat(), "end_date": end.isoformat(),
            "total_seconds": total_seconds, "total_minutes": round(total_seconds / 60.0, 2),
            "by_day": all_days,
            "note": "Runtime is estimated from recorded logical ON/OFF states. It is not proof of physical relay operation or water flow.",
        }

    def alert_history(self, start_date: str, end_date: str) -> dict[str, Any]:
        start_ts, end_ts, start, end = self._date_range(start_date, end_date)
        self.flush()
        with self._db() as conn:
            rows = conn.execute(
                """SELECT node_id,alert_type,severity,message,started_at,resolved_at,details_json
                FROM alerts WHERE started_at>=? AND started_at<? ORDER BY started_at""",
                (start_ts, end_ts),
            ).fetchall()
        alerts = []
        for row in rows:
            item = dict(row)
            item["details"] = json.loads(item.pop("details_json") or "{}")
            alerts.append(item)
        return {
            "start_date": start.isoformat(), "end_date": end.isoformat(),
            "count": len(alerts), "alerts": alerts,
        }

    def compare_days(self, date_a: str, date_b: str) -> dict[str, Any]:
        return {"day_a": self.daily_summary(date_a), "day_b": self.daily_summary(date_b)}

    def close(self, timeout: float = 5.0) -> None:
        if self._closed:
            return
        self.flush()
        self._closed = True
        try:
            self._queue.put(None, timeout=timeout)
            self._writer.join(timeout=timeout)
        except queue.Full:
            print("# History writer did not stop cleanly; it is a daemon thread")
