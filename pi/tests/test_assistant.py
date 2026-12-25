import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from gateway import assistant, shared  # noqa: E402


class Assistant(unittest.TestCase):
    def setUp(self):
        shared.latest.clear(); shared.analytics.clear(); shared.ambient.clear()

    def test_split_action(self):
        self.assertEqual(assistant.split_action("Water now.\nACTION: pump_on"), ("Water now.", "pump_on"))
        self.assertEqual(assistant.split_action("Fine.\nACTION: none"), ("Fine.", None))
        self.assertEqual(assistant.split_action("Fine.\nACTION: rm -rf"), ("Fine.", None))   # only known commands
        self.assertEqual(assistant.split_action("No action line"), ("No action line", None))

    def _live(self, **kw):
        d = dict(temp=29.0, hum=60.0, soil=53.0, valid=1, mode="AUTO", irrigation="IDLE", climate="FAN_OFF",
                 pump=0, fan=0, need_water=1, need_air=0, decider="rules", sensor_errors=0)
        d.update(kw)
        shared.latest.update(d)
        shared.esp.update(online=True, last_seen=__import__("time").time())

    def test_offline_dry_soil_manual_suggests_pump(self):
        self._live(mode="MANUAL")
        text, action = assistant.offline_answer(assistant.snapshot())
        self.assertIn("dry", text); self.assertEqual(action, "pump_on")

    def test_offline_fault_never_suggests(self):
        self._live(valid=0, mode="FAULT", sensor_errors=4)
        text, action = assistant.offline_answer(assistant.snapshot())
        self.assertIn("fault", text.lower()); self.assertIsNone(action)

    def test_answer_without_key_uses_offline(self):
        self._live()
        with mock.patch.object(assistant.config, "GEMINI_API_KEY", ""):
            r = assistant.answer("Should I water?")
        self.assertEqual(r["provider"], "offline")

    def test_answer_with_llm(self):
        self._live()
        with mock.patch.object(assistant.config, "GEMINI_API_KEY", "x"), \
             mock.patch.object(assistant, "ask_gemini", return_value="Soil is 53 %, below 60 %.\nACTION: none") as g:
            r = assistant.answer("Should I water?")
        self.assertTrue(r["provider"].startswith("gemini")); self.assertIsNone(r["action"])
        snap = g.call_args[0][1]
        self.assertEqual(snap["esp32"]["soil"], 53.0); self.assertEqual(snap["thresholds"]["soil_water_below_pct"], 60.0)

    def test_answer_falls_back_when_network_fails(self):
        self._live()
        with mock.patch.object(assistant.config, "GEMINI_API_KEY", "x"), \
             mock.patch.object(assistant, "ask_gemini", side_effect=OSError("no internet")):
            r = assistant.answer("Should I water?")
        self.assertIn("LLM unavailable", r["answer"])


if __name__ == "__main__":
    unittest.main()
