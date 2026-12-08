import os
import sys
import tempfile
import types as py_types
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from assistant import FUNCTION_SCHEMAS, GreenhouseAssistant  # noqa: E402
from history_store import HistoryStore  # noqa: E402


class FakePart:
    def __init__(self, name=None, args=None, function_call=None, text=None, response=None):
        self.name = name
        self.args = args
        self.function_call = function_call
        self.text = text
        self.response = response

    @classmethod
    def from_text(cls, text):
        return cls(text=text)

    @classmethod
    def from_function_call(cls, name, args):
        return cls(name=name, args=args)

    @classmethod
    def from_function_response(cls, name, response):
        return cls(name=name, response=response)


class FakeContent:
    def __init__(self, role, parts):
        self.role = role
        self.parts = parts


class FakeFunctionDeclaration:
    def __init__(self, **kwargs):
        self.kwargs = kwargs


class FakeTool:
    def __init__(self, **kwargs):
        self.kwargs = kwargs


class FakeGenerateContentConfig:
    def __init__(self, **kwargs):
        self.kwargs = kwargs


class FakeTypes:
    Content = FakeContent
    Part = FakePart
    FunctionDeclaration = FakeFunctionDeclaration
    Tool = FakeTool
    GenerateContentConfig = FakeGenerateContentConfig


class FakeCall:
    def __init__(self, name, args):
        self.name = name
        self.function_call = py_types.SimpleNamespace(name=name, args=args)


class FakeResponse:
    def __init__(self, text="", function_calls=None, content=None):
        self.text = text
        self.function_calls = function_calls or []
        self.candidates = [py_types.SimpleNamespace(content=content)] if content is not None else []


class FakeModels:
    def __init__(self):
        self.calls = 0
        self.contents = []

    def generate_content(self, **kwargs):
        self.calls += 1
        self.contents.append(kwargs["contents"])
        if self.calls == 1:
            call = FakeCall("get_daily_summary", {"date": "2026-12-07"})
            model_content = FakeContent("model", [FakePart(name="get_daily_summary", args={"date": "2026-12-07"})])
            return FakeResponse(function_calls=[call], content=model_content)
        return FakeResponse(text="Ngày này chưa có đủ dữ liệu lịch sử để kết luận.")


class FakeClient:
    def __init__(self):
        self.models = FakeModels()


class FakeCapacityError(Exception):
    code = 503


class FakeFallbackModels:
    def __init__(self):
        self.models_used = []
        self.fallback_calls = 0

    def generate_content(self, **kwargs):
        model = kwargs["model"]
        self.models_used.append(model)
        if model == "test-primary":
            raise FakeCapacityError("503 UNAVAILABLE: high demand")
        self.fallback_calls += 1
        if self.fallback_calls == 1:
            call = FakeCall("get_daily_summary", {"date": "2026-12-07"})
            model_content = FakeContent(
                "model",
                [FakePart(name="get_daily_summary", args={"date": "2026-12-07"})],
            )
            return FakeResponse(function_calls=[call], content=model_content)
        return FakeResponse(text="Đây là câu trả lời từ model dự phòng.")


class AssistantToolTests(unittest.TestCase):
    def setUp(self):
        self.google_module = py_types.ModuleType("google")
        self.google_genai_module = py_types.ModuleType("google.genai")
        self.google_genai_types_module = py_types.ModuleType("google.genai.types")
        self.fake_client = FakeClient()
        self.google_genai_module.Client = lambda api_key: self.fake_client
        self.google_genai_module.types = FakeTypes
        self.google_genai_types_module.GenerateContentConfig = FakeGenerateContentConfig
        self.google_genai_types_module.Content = FakeContent
        self.google_genai_types_module.Part = FakePart
        self.google_genai_types_module.FunctionDeclaration = FakeFunctionDeclaration
        self.google_genai_types_module.Tool = FakeTool
        self.google_module.genai = self.google_genai_module

    def test_read_only_function_call_loop(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            history = HistoryStore(Path(temp_dir) / "history.db")
            try:
                with patch.dict(os.environ, {"GEMINI_API_KEY": "test-key", "GEMINI_MODEL": "test-model"}):
                    with patch.dict(sys.modules, {
                        "google": self.google_module,
                        "google.genai": self.google_genai_module,
                        "google.genai.types": self.google_genai_types_module,
                    }):
                        assistant = GreenhouseAssistant(history, lambda: {"GH_NODE_01": {"temp": 29.0}})
                        answer = assistant.ask("Tình hình ngày 07/12 thế nào?")
                self.assertIn("chưa có đủ dữ liệu", answer)
                self.assertEqual(self.fake_client.models.calls, 2)
                second_request_contents = self.fake_client.models.contents[1]
                self.assertEqual(second_request_contents[-1].role, "user")
                self.assertTrue(second_request_contents[-1].parts[0].response["ok"])
                declared_names = {item["name"] for item in FUNCTION_SCHEMAS}
                self.assertEqual(len(declared_names), 9)
                self.assertTrue({"control_fan", "control_pump", "control_led"} <= declared_names)
                self.assertFalse(any(name.lower().startswith("set") for name in declared_names))
            finally:
                history.close()

    def test_503_uses_fallback_model_for_entire_tool_turn(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            history = HistoryStore(Path(temp_dir) / "history.db")
            try:
                fallback_models = FakeFallbackModels()
                self.fake_client.models = fallback_models
                with patch.dict(os.environ, {
                    "GEMINI_API_KEY": "test-key",
                    "GEMINI_MODEL": "test-primary",
                    "GEMINI_FALLBACK_MODEL": "test-fallback",
                }):
                    with patch.dict(sys.modules, {
                        "google": self.google_module,
                        "google.genai": self.google_genai_module,
                        "google.genai.types": self.google_genai_types_module,
                    }):
                        assistant = GreenhouseAssistant(history, lambda: {})
                        answer = assistant.ask("Tình hình ngày 07/12 thế nào?")
                self.assertIn("model dự phòng", answer)
                self.assertEqual(
                    fallback_models.models_used,
                    ["test-primary", "test-fallback", "test-fallback"],
                )
            finally:
                history.close()

    def test_missing_key_does_not_require_google_sdk(self):
        with patch.dict(os.environ, {}, clear=True):
            assistant = GreenhouseAssistant(object(), lambda: {})
        self.assertFalse(assistant.available)
        with self.assertRaisesRegex(RuntimeError, "GEMINI_API_KEY"):
            assistant.ask("Xin chào")

    def test_dispatch_rejects_unknown_control_function(self):
        assistant = GreenhouseAssistant(object(), lambda: {})
        with self.assertRaisesRegex(ValueError, "Unknown assistant tool"):
            assistant._dispatch("setPump", {"value": True})

    def test_missing_sdk_does_not_raise_when_key_is_present(self):
        with patch.dict(os.environ, {"GEMINI_API_KEY": "test-key"}):
            with patch.dict(sys.modules, {"google": None, "google.genai": None, "google.genai.types": None}):
                assistant = GreenhouseAssistant(object(), lambda: {})
        self.assertFalse(assistant.available)
        self.assertIsNotNone(assistant.import_error)
        with self.assertRaisesRegex(RuntimeError, "Google Gen AI SDK is unavailable"):
            assistant.ask("Xin chào")


if __name__ == "__main__":
    unittest.main()
