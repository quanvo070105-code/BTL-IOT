# Gateway History + Gemini Virtual Assistant

This Gateway update adds local SQLite history and a Gemini assistant (history queries + device control in MANUAL mode) while preserving the existing Sink JSON protocol, Serial intake path, CoreIOT MQTT publishing, and RPC/ACK handling.

## What changed

- `gateway.py`: retains the existing `run()` -> newline buffer -> `handle_line()` -> `on_tele()` / `on_ack()` path. History enqueueing happens only after a valid JSON object and known node ID have been accepted. Gemini is initialized as an optional service; a missing key or missing SDK does not prevent the Gateway from receiving Sink JSON.
- `history_store.py`: SQLite database, WAL mode, and a background writer queue. Serial ingestion does not wait for database writes.
- `assistant.py`: Google Gen AI SDK integration using Gemini `generate_content()` and manual Function Calling. The model can call six read-only HistoryStore functions and three control functions (`control_fan`, `control_pump`, `control_led`). Control is delegated to `Gateway.assistant_control()`, which only works in MANUAL mode (returns `locked_auto` in AUTO) and when the node is online.
- `local_ui.py`: chat panel and `/api/chat`, plus read-only history endpoints. Existing `/api/status` and `/api/cmd` remain unchanged.
- `tests/`: regression tests cover the Gemini tool loop, missing-key behavior, SQLite history, Local UI routes, and Sink JSON ingest.

## Install / update safely

1. Stop the currently running Gateway.
2. Back up your current `gateway` folder, especially `.env`, `history.db`, and any custom configuration.
3. Copy the files from this package's `gateway/` folder into your project's Gateway folder. Review the files before overwriting. **Do not overwrite your existing `.env` or `history.db`.**
4. Add these settings to the existing `gateway/.env`:

   ```ini
   GEMINI_API_KEY=your_google_ai_studio_api_key
   GEMINI_MODEL=gemini-3.8-flash
   GEMINI_FALLBACK_MODEL=gemini-3.5-flash-lite
   ```

   Create a key at <https://aistudio.google.com/api-keys>. Keep `COREIOT_HOST`, `COREIOT_PORT`, and `GW_TOKEN` unchanged. Never put the key in HTML/JavaScript or commit `.env` to Git.
5. From the Gateway directory, install/update dependencies:

   ```powershell
   python -m pip install -r requirements.txt
   ```

6. Run the regression tests before connecting the physical Sink:

   ```powershell
   python -m unittest discover -s tests -v
   ```

7. Start the Fake Sink first in one terminal, then start Gateway in another:

   ```powershell
   # Terminal 1
   python fake_sink.py

   # Terminal 2 (dry mode: no CoreIOT MQTT connection)
   python gateway.py --dry
   ```

   Open <http://localhost:8080>. Check that telemetry appears and that `history.db` is created. Test Chat only after the Gemini key and SDK are configured.
8. After Fake Sink tests pass, stop both processes and start Gateway with the same COM-port command used for your real Sink, for example `python gateway.py --port COM13`. Do not run two Gateway processes against the same COM port.

## Gemini configuration and Free Tier notes

- Official Python package: `google-genai`.
- Primary model: `gemini-3.8-flash`.
- Fallback model: `gemini-3.5-flash-lite`. It is called only when the primary returns HTTP 503 (temporary capacity/unavailable). The same fallback model is retained throughout the current tool-calling turn.
- Both models currently list Free Tier input/output token pricing and support Function Calling. Actual availability and request limits still depend on Google account/project quotas and service capacity. Check Google AI Studio for current limits.
- The Google Gen AI SDK already retries transient 5xx errors. If those retries still end in 503, the Gateway tries the fallback model once. This cannot guarantee success when Google's service is broadly unavailable.
- Free Tier requests may be used by Google to improve its products under the applicable terms. Do not send passwords, private credentials, or unrelated personal information to the model. The assistant sends only the current greenhouse snapshot, the user's question, and tool results needed to answer it.
- The assistant does not use Google Search grounding or any paid external tool.
- If `GEMINI_API_KEY` is empty, the Gateway still runs and saves SQLite history; only `/api/chat` is unavailable.
- Set `GEMINI_FALLBACK_MODEL=` to disable the secondary model. A 503 from both models is returned as a clear temporary-capacity message; it does not stop Serial ingestion or SQLite logging.
- If the SDK is missing, run `python -m pip install -r requirements.txt`. The Serial reader is still independent of Gemini initialization.

## History behavior and limitations

- Database default: `history.db` in the Gateway working directory. It is created automatically and should not be committed. A custom path can be selected with `--history-db`.
- History starts when this updated Gateway is first run. It does not backfill old records from CoreIOT/cloud history.
- Greenhouse telemetry and Soil BLE readings are stored separately using the Gateway local receipt timestamp.
- One irrigation cycle is counted only when an observed device state changes from `OFF` to `ON`. An initial `UNKNOWN` -> `OFF` observation is not counted.
- Firmware currently disables physical relay outputs (`GH_RELAYS_ENABLED 0`). The assistant describes Pump/Fan/LED as logical Sink/Gateway states, not proof of physical watering or electrical switching.
- Alert history is derived from the configured project thresholds. They are project automation thresholds, not universal plant-care recommendations.
- Current sensors measure conditions inside the greenhouse. Outdoor weather history is not integrated.

## Safety and architecture boundaries

- Gemini tools are allow-listed in `assistant.py`: six read-only history functions and three control functions.
- Control functions go through `Gateway.assistant_control()`: rejected with `locked_auto` in AUTO mode and `node_offline` when the node is silent, so RuleChain automation is never overridden.
- Local device control from the UI buttons still uses `/api/cmd` -> `Gateway.local_command()`.
- Do not change `Gateway.run()`, the serial line buffer, `handle_line()`, `on_tele()`, `on_ack()`, Sink JSON fields, or the firmware protocol as part of the Gemini integration.

## Regression tests

Run:

```powershell
python -m unittest discover -s tests -v
```

The tests validate a mocked Gemini Function Calling round-trip, reject unapproved control functions, check no-key behavior, verify SQLite history queries, exercise Local UI routes, and feed `hello`, `tele`, `ble`, and `ack` JSON messages through the existing `Gateway.handle_line()` path.

These are software tests using simulated JSON and a mocked Gemini client. They do not replace a final test with the real Sink over its COM port or a live Gemini API key.
