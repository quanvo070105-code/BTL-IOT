"""Gemini assistant for the Smart Greenhouse Gateway.

The LLM can call explicitly allow-listed history-query and device-control
functions. Device commands are delegated to gateway.py through a callback;
this module never writes to Serial or changes the Sink JSON protocol.
"""
from __future__ import annotations

import json
import os
from datetime import datetime
from typing import Any


# Keep these JSON schemas provider-neutral. They are converted to Gemini
# FunctionDeclaration objects during client initialization.
FUNCTION_SCHEMAS: list[dict[str, Any]] = [
    {
        "name": "get_daily_summary",
        "description": (
            "Get measured greenhouse and soil statistics, TinyML label counts, "
            "Pump ON-cycle count, and alert count for one local calendar date."
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "date": {"type": "string", "description": "Local date in YYYY-MM-DD format."}
            },
            "required": ["date"],
            "additionalProperties": False,
        },
    },
    {
        "name": "get_irrigation_summary",
        "description": (
            "Count observed logical Pump OFF-to-ON cycles per day across a date range. "
            "This is not a measurement of actual water volume."
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "start_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
                "end_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
            },
            "required": ["start_date", "end_date"],
            "additionalProperties": False,
        },
    },
    {
        "name": "get_device_events",
        "description": "List recorded state changes for Pump, Fan, or LED during a local date range.",
        "parameters": {
            "type": "object",
            "properties": {
                "device": {"type": "string", "enum": ["pump", "fan", "led"]},
                "start_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
                "end_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
            },
            "required": ["device", "start_date", "end_date"],
            "additionalProperties": False,
        },
    },
    {
        "name": "get_device_runtime",
        "description": (
            "Estimate total logical ON duration per day for Pump, Fan, or LED "
            "from recorded transitions over an inclusive local date range."
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "device": {"type": "string", "enum": ["pump", "fan", "led"]},
                "start_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
                "end_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
            },
            "required": ["device", "start_date", "end_date"],
            "additionalProperties": False,
        },
    },
    {
        "name": "get_alert_history",
        "description": "List threshold/trend alerts that started during a local date range and whether they were resolved.",
        "parameters": {
            "type": "object",
            "properties": {
                "start_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
                "end_date": {"type": "string", "description": "Inclusive local date YYYY-MM-DD."},
            },
            "required": ["start_date", "end_date"],
            "additionalProperties": False,
        },
    },
    {
        "name": "compare_days",
        "description": "Compare recorded greenhouse and soil statistics for two local calendar dates.",
        "parameters": {
            "type": "object",
            "properties": {
                "date_a": {"type": "string", "description": "Local date YYYY-MM-DD."},
                "date_b": {"type": "string", "description": "Local date YYYY-MM-DD."},
            },
            "required": ["date_a", "date_b"],
            "additionalProperties": False,
        },
    },
    {
        "name": "control_fan",
        "description": "Turn greenhouse fan ON or OFF. Use only when user explicitly requests it.",
        "parameters": {
            "type": "object",
            "properties": {
                "value": {
                    "type": "boolean",
                    "description": "true = ON, false = OFF"
                },
            },
            "required": ["value"],
            "additionalProperties": False
        },
    },
    {
        "name": "control_pump",
        "description": "Turn irrigation pump ON or OFF when explicitly requested.",
        "parameters": {
            "type": "object",
            "properties": {
                "value": {
                    "type": "boolean",
                    "description": "true = ON, false = OFF"
                },
            },
            "required": ["value"],
            "additionalProperties": False
        },
    },
    {
        "name": "control_led",
        "description": "Turn greenhouse LED ON or OFF when explicitly requested.",
        "parameters": {
            "type": "object",
            "properties": {
                "value": {
                    "type": "boolean",
                    "description": "true = ON, false = OFF"
                },
            },
            "required": ["value"],
            "additionalProperties": False
        },
    },
]

INSTRUCTIONS = """You are Greenhouse Assistant for a student Smart Greenhouse IoT project.
Answer in Vietnamese unless the user explicitly uses another language. Be concise,
helpful, and base factual claims on the current snapshot or history tools.

You may query history and control Pump/Fan/LED using
the explicitly provided functions.

Only execute control functions when the user clearly
instructs you to turn a named device ON or OFF.

Questions asking for recommendations do not authorize
device control.

For a device-control function, claim success only when its returned
result has ok=true AND acknowledged=true. If either is false or missing,
explain that the command was not confirmed and report the actual error.

Physical relay outputs are currently disabled in the
firmware. An ACK confirms only the logical state
accepted by Sink, not physical actuator operation. Never invent missing
measurements, dates, watering counts, weather, or outcomes. If a requested date
has no records, say that Gateway has no recorded data for that date. Historical
records begin only after local history logging was enabled; do not imply that
SQLite contains older CoreIOT/cloud history.

Project automation rules currently configured in RuleChain:
- Hot/dry condition: temperature >= 34 C and air humidity < 50%.
- TinyML warming recommendation: ai_label='warming' and ai_conf >= 0.70.
- Pump hysteresis: soil moisture < 30% requests ON; >= 45% requests OFF.
- LED: light < 20% requests ON; > 30% requests OFF.
These are this project's configured automation thresholds, not universal
agronomic recommendations.

IMPORTANT: Pump/Fan/LED states are logical Sink/Gateway states. Firmware currently
has physical relay outputs disabled, so never claim that water actually flowed or
that a physical load switched. Say 'Pump state changed/was commanded' instead.
A Pump cycle is counted only from an observed OFF -> ON transition. It is not a
water-volume measurement. Runtime cannot be inferred where transitions are missing.

The available sensor history describes conditions INSIDE the greenhouse, not
outdoor weather. Do not infer rain, outdoor temperature, wind, or weather quality
from indoor sensors. For a question about outside weather, explain that an external
weather-history service is not connected.

When useful, state the date range and number of records behind your answer. If
statistics are sparse or history has just started, disclose that limitation.


OUTPUT FORMATTING RULES:

1. Never use LaTeX, MathJax, or TeX formatting.
   Do not use:
   - $...$
   - $$...$$
   - \\( ... \\)
   - \\[ ... \\]
   - \\text{}, \\frac{}, \\ge, \\le, or other LaTeX commands.

2. Use plain text and Unicode mathematical symbols instead.

   Examples:
   - 25.1 °C instead of $25.1^\\circ\\text{C}$
   - 67.8% instead of $67.8\\%$
   - temperature ≥ 34 °C
   - humidity < 50%
   - soil moisture ≤ 30%
   - confidence ≥ 0.70

3. For equations and algorithms:
   - Use readable plain-text expressions.
   - Use ^ for exponents, / for division, and * for multiplication.
   - Use Unicode symbols such as ≥, ≤, ≈, ×, and Δ when appropriate.
   - Put short technical expressions in inline code when useful.

   Examples:
   - WCL weight: w_i = 1 / d_i^p
   - Mean: x_avg = sum(x_i) / n
   - Percentage change: ((new - old) / old) * 100%

4. Response structure:
   - Use short paragraphs and bullet points.
   - Use headings only when the answer contains multiple sections.
   - Highlight important results using bold text.
   - Use code formatting for technical variable names, JSON keys,
     and configuration values.
   - Avoid excessively long paragraphs.

5. For sensor readings, always include units.
   For example: 25.1 °C, 67.8%, 350 lux.

6. Do not repeat the same conclusion in multiple sections.
   Keep explanations technically accurate and easy to read.

"""


class GreenhouseAssistant:
    """Gemini assistant with bounded history and device-control tool calls."""

    MAX_QUESTION_LENGTH = 2000
    MAX_TOOL_ROUNDS = 5
    MAX_TOOL_CALLS = 10

    def __init__(self, history, snapshot_provider, control_callback=None):
        self.history = history
        self.snapshot_provider = snapshot_provider
        self.control_callback = control_callback
        self.api_key = os.getenv("GEMINI_API_KEY", "").strip()
        self.model = os.getenv("GEMINI_MODEL", "gemini-3.8-flash").strip() or "gemini-3.8-flash"
        # Secondary Free Tier model used only when the primary model returns 503.
        # Set GEMINI_FALLBACK_MODEL= to disable fallback.
        self.fallback_model = os.getenv(
            "GEMINI_FALLBACK_MODEL", "gemini-3.5-flash-lite"
        ).strip()
        self.client = None
        self.import_error: str | None = None
        self._types = None
        self._tool = None

        if not self.api_key:
            return

        try:
            from google import genai
            from google.genai import types

            self.client = genai.Client(api_key=self.api_key)
            self._types = types
            declarations = [
                types.FunctionDeclaration(
                    name=spec["name"],
                    description=spec["description"],
                    parameters_json_schema=spec["parameters"],
                )
                for spec in FUNCTION_SCHEMAS
            ]
            self._tool = types.Tool(function_declarations=declarations)
        except Exception as exc:  # optional LLM dependency must not prevent telemetry ingest
            self.client = None
            self.import_error = str(exc)

    @property
    def available(self) -> bool:
        return self.client is not None and self._tool is not None

    def _dispatch(self, name: str, arguments: dict[str, Any]) -> dict[str, Any]:
        """Dispatch allow-listed history queries or one delegated device command."""
        if not isinstance(arguments, dict):
            raise ValueError("Tool arguments must be a JSON object")
        if name == "get_daily_summary":
            return self.history.daily_summary(arguments["date"])
        if name == "get_irrigation_summary":
            return self.history.irrigation_summary(arguments["start_date"], arguments["end_date"])
        if name == "get_device_events":
            return self.history.device_events(arguments["device"], arguments["start_date"], arguments["end_date"])
        if name == "get_device_runtime":
            return self.history.device_runtime(arguments["device"], arguments["start_date"], arguments["end_date"])
        if name == "get_alert_history":
            return self.history.alert_history(arguments["start_date"], arguments["end_date"])
        if name == "compare_days":
            return self.history.compare_days(arguments["date_a"], arguments["date_b"])
        control_targets = {
            "control_fan": "fan",
            "control_pump": "pump",
            "control_led": "led",
        }

        if name in control_targets:
            value = arguments.get("value")

            if type(value) is not bool:
                raise ValueError("Control value must be boolean")

            if self.control_callback is None:
                raise RuntimeError("Device control is not configured")

            return self.control_callback(
                control_targets[name],
                value,
            )

        raise ValueError(f"Unknown assistant tool: {name}")

    @staticmethod
    def _get_function_call_name_and_args(call: Any) -> tuple[str, dict[str, Any]]:
        """Handle SDK Part.function_call and FunctionCall-shaped objects."""
        nested = getattr(call, "function_call", None)
        name = getattr(call, "name", None) or getattr(nested, "name", None)
        args = getattr(nested, "args", None)
        if args is None:
            args = getattr(call, "args", None)
        if args is None:
            args = {}
        if not isinstance(args, dict):
            # SDK Struct/dict-like payloads can expose a mapping conversion.
            try:
                args = dict(args)
            except Exception as exc:
                raise ValueError("Gemini returned invalid function arguments") from exc
        if not isinstance(name, str) or not name:
            raise ValueError("Gemini returned a function call without a name")
        return name, args

    @staticmethod
    def _is_capacity_error(exc: Exception) -> bool:
        """Return True only for Gemini HTTP 503 capacity/unavailable errors."""
        code = getattr(exc, "code", None)
        if code == 503:
            return True
        status_code = getattr(exc, "status_code", None)
        if status_code == 503:
            return True
        message = str(exc).lower()
        return "503" in message and ("unavailable" in message or "high demand" in message)

    def _call_model(self, contents, active_model: str):
        """Call the active model; fall back only if the primary is capacity-limited.

        The caller retains the returned model name for the rest of the same
        function-calling turn, so model/tool conversation history stays coherent.
        """
        from google.genai import types

        config = types.GenerateContentConfig(
            system_instruction=INSTRUCTIONS,
            tools=[self._tool],
            temperature=0.2,
            max_output_tokens=900,
        )

        try:
            response = self.client.models.generate_content(
                model=active_model,
                contents=contents,
                config=config,
            )
            return response, active_model
        except Exception as primary_exc:
            can_fallback = (
                active_model == self.model
                and self.fallback_model
                and self.fallback_model != self.model
                and self._is_capacity_error(primary_exc)
            )
            if not can_fallback:
                raise

            print(
                "[Assistant] Gemini primary model returned 503; "
                f"retrying this chat turn with fallback model {self.fallback_model}."
            )
            try:
                response = self.client.models.generate_content(
                    model=self.fallback_model,
                    contents=contents,
                    config=config,
                )
                return response, self.fallback_model
            except Exception as fallback_exc:
                if self._is_capacity_error(fallback_exc):
                    raise RuntimeError(
                        "Gemini đang tạm quá tải ở cả hai model "
                        f"({self.model} và {self.fallback_model}). "
                        "Dữ liệu Gateway và lịch sử SQLite vẫn hoạt động bình thường. "
                        "Bạn hãy thử gửi lại câu hỏi sau ít phút."
                    ) from fallback_exc
                raise RuntimeError(
                    "Model Gemini chính đang quá tải (503) và model dự phòng "
                    f"{self.fallback_model} không gọi được: {fallback_exc}"
                ) from fallback_exc

    def ask(self, message: str) -> str:
        message = (message or "").strip()
        if not message:
            raise ValueError("Please enter a question.")
        if len(message) > self.MAX_QUESTION_LENGTH:
            raise ValueError(f"Question is too long (maximum {self.MAX_QUESTION_LENGTH} characters).")
        if self.client is None or self._tool is None:
            if self.import_error:
                raise RuntimeError(
                    "Google Gen AI SDK is unavailable: "
                    f"{self.import_error}. Install gateway requirements and restart."
                )
            raise RuntimeError("GEMINI_API_KEY is not configured. Add it to gateway/.env and restart Gateway.")

        now = datetime.now().astimezone()
        snapshot = self.snapshot_provider()
        user_content = (
            f"Local date and time: {now.isoformat(timespec='seconds')}\n"
            f"Current Gateway snapshot (JSON): {json.dumps(snapshot, ensure_ascii=False, default=str)}\n\n"
            f"User question: {message}"
        )
        types = self._types
        contents = [
            types.Content(role="user", parts=[types.Part.from_text(text=user_content)])
        ]

        total_tool_calls = 0
        control_tool_calls = 0

        control_tool_names = {
            "control_fan",
            "control_pump",
            "control_led"
        }
        active_model = self.model
        for _ in range(self.MAX_TOOL_ROUNDS + 1):
            response, active_model = self._call_model(contents, active_model)
            calls = list(getattr(response, "function_calls", None) or [])
            if not calls:
                answer = (getattr(response, "text", None) or "").strip()
                return answer or "Tôi chưa tạo được câu trả lời. Bạn thử diễn đạt câu hỏi cụ thể hơn nhé."

            if total_tool_calls + len(calls) > self.MAX_TOOL_CALLS:
                raise RuntimeError("Assistant exceeded the maximum number of tool calls for one question.")

            candidates = getattr(response, "candidates", None) or []
            model_content = getattr(candidates[0], "content", None) if candidates else None
            if model_content is None:
                # Defensive fallback for test doubles / SDK response variants.
                function_parts = []
                for call in calls:
                    name, args = self._get_function_call_name_and_args(call)
                    function_parts.append(types.Part.from_function_call(name=name, args=args))
                model_content = types.Content(role="model", parts=function_parts)
            contents.append(model_content)

            # Parse the whole batch before executing anything. This prevents
            # Gemini from issuing two actuator commands in one response and
            # having the first command execute before the second is rejected.
            parsed_calls = [
                self._get_function_call_name_and_args(call)
                for call in calls
            ]
            control_calls_in_batch = sum(
                1 for name, _ in parsed_calls if name in control_tool_names
            )
            reject_control_batch = (
                control_tool_calls + control_calls_in_batch > 1
            )
            # Count attempted control calls even when this batch is rejected,
            # so the model cannot retry a second actuator command in a later round.
            control_tool_calls += control_calls_in_batch

            function_response_parts = []
            for name, arguments in parsed_calls:
                try:
                    if name in control_tool_names and reject_control_batch:
                        raise ValueError(
                            "Chi cho phep mot lenh dieu khien "
                            "trong moi cau hoi. Khong co lenh nao "
                            "trong nhom nay duoc thuc thi."
                        )

                    result = self._dispatch(name, arguments)
                    if name in control_tool_names:
                        # Surface the callback's ACK status at the top level
                        # so the model cannot confuse a rejected command with success.
                        function_response = {
                            "ok": isinstance(result, dict) and result.get("ok") is True,
                            "acknowledged": (
                                isinstance(result, dict)
                                and result.get("acknowledged") is True
                            ),
                            "result": result,
                        }
                    else:
                        function_response = {"ok": True, "result": result}
                except Exception as exc:  # report tool errors to Gemini; never affect Serial reader
                    function_response = {"ok": False, "error": str(exc)}
                function_response_parts.append(
                    types.Part.from_function_response(name=name, response=function_response)
                )
                total_tool_calls += 1

            contents.append(types.Content(role="user", parts=function_response_parts))

        raise RuntimeError("Assistant exceeded the maximum number of history-query rounds for one question.")
