"""Keep the shipped Chinese overlay complete for the native hotkey editor."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OVERLAY = ROOT / "modern/translations/stringtable98.llf"


class HotkeyTranslationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = []
        for line in OVERLAY.read_text(encoding="utf-8-sig").splitlines():
            if line and not line.startswith("#"):
                key, value = line.split(": ", 1)
                cls.rows.append((key, value))
        cls.entries = dict(cls.rows)
        cls.source = (ROOT / "modern/game/hotkey_dialog.cpp").read_text(encoding="utf-8")
        cls.source += (ROOT / "modern/game/hotkey_settings.cpp").read_text(encoding="utf-8")

    def test_all_new_labels_are_translated(self):
        labels = set(re.findall(r'"(TXT_(?:HK_|ATTACK_MOVE)[A-Z0-9_]*)"', self.source))
        self.assertGreaterEqual(len(labels), 39)
        for label in labels | {"GUI:KeyboardOptions"}:
            with self.subTest(label=label):
                self.assertIn(label, self.entries)
                self.assertRegex(self.entries[label], r"[\u3400-\u9fff]")

    def test_no_duplicate_or_empty_entries(self):
        self.assertEqual(len({k.casefold() for k, _ in self.rows}), len(self.rows))
        for key, value in self.rows:
            with self.subTest(label=key):
                self.assertTrue(value)
                self.assertLessEqual(len(key.encode("utf-8")), 255)

    def test_format_arguments_match_call_sites(self):
        calls = re.findall(r'Text\("(TXT_HK_[A-Z0-9_]+)",L"([^"\n]*)"', self.source)
        self.assertTrue(calls)
        for label, english in calls:
            with self.subTest(label=label):
                self.assertEqual(re.findall(r"%(?:zu|[dsu])", english),
                                 re.findall(r"%(?:zu|[dsu])", self.entries[label]))
        self.assertEqual(self.entries["TXT_HK_STATUS"].count("%zu"), 3)

    def test_existing_cloud_overlay_is_retained(self):
        for label in ("YRHUD:TitleGPU", "YRHUD:TitleCPU", "YRHUD:Clouds",
                      "YRHUD:CloudOpacity", "YRHUD:CloudSpeed", "YRHUD:SMAA"):
            self.assertIn(label, self.entries)


if __name__ == "__main__":
    unittest.main()
