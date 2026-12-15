import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("collect", Path(__file__).parents[1] / "tools/collect-results.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class CollectorTests(unittest.TestCase):
    def test_wrong_json_types(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            folder = root / "00000001"
            folder.mkdir()
            (folder / "summary.json").write_text("[]")
            (folder / "started.json").write_text("[]")
            self.assertEqual(module.collect(root)[0]["status"], "INCOMPLETE")

    def test_complete_failed_and_interrupted(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name, result in [("00000001", {"status": "PASS", "model": "Pi 3B"}),
                                 ("00000002", {"status": "FAIL", "failure": "DHCP timeout"}),
                                 ("00000003", None), ("00000004", "{broken")]:
                folder = root / name
                folder.mkdir()
                (folder / "started.json").write_text(json.dumps({"model": "Pi 3A+"}))
                if result is not None:
                    (folder / "summary.json").write_text(result if isinstance(result, str) else json.dumps(result))
            rows = module.collect(root)
            self.assertEqual([row["status"] for row in rows], ["PASS", "FAIL", "INCOMPLETE", "INCOMPLETE"])
            self.assertEqual(rows[2]["model"], "Pi 3A+")
            self.assertEqual(rows[1]["failure"], "DHCP timeout")


if __name__ == "__main__":
    unittest.main()
