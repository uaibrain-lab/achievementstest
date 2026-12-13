import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import collect_ra as ra

def entry(i, revision="2026-12-01"):
    return {"ID": i, "ConsoleID": 21, "Title": f"Game {i}",
            "NumAchievements": 1, "Hashes": [f"{i:032x}"], "DateModified": revision}

def details(i):
    return {"ID": i, "ConsoleID": 21, "Title": f"Game {i}", "Achievements": {
        "1": {"ID": i, "Title": "Achievement", "Description": "Description",
              "Points": 5, "MemAddr": "NEVER_STORE_THIS", "BadgeName": "unapproved"}}}

class FakeClient:
    def __init__(self, budget=100, revision="2026-12-01"):
        self.budget, self.calls, self.revision = budget, [], revision
    def get(self, endpoint, **params):
        if self.budget <= 0:
            raise ra.StopCollection("budget")
        self.budget -= 1
        self.calls.append((endpoint, params))
        if endpoint == "API_GetGameList.php":
            return [entry(i, self.revision) for i in (1, 2, 3)][params["o"]:params["o"]+params["c"]]
        return details(int(params["i"]))

class CollectTest(unittest.TestCase):
    def test_resume_offline_refresh(self):
        with tempfile.TemporaryDirectory() as root, patch.object(ra, "PAGE", 2):
            cache, output = Path(root)/"cache", Path(root)/"catalog"
            with self.assertRaises(ra.StopCollection):
                ra.collect(FakeClient(3), cache, output, "fixture", "1")
            self.assertFalse(output.exists())
            self.assertTrue((cache/"games/1.json").exists())
            self.assertNotIn("NEVER_STORE_THIS", (cache/"games/1.json").read_text())
            client = FakeClient(2)
            self.assertEqual(ra.collect(client, cache, output, "fixture", "1"), (3, 3))
            self.assertEqual(len(client.calls), 2)
            previous = output.read_bytes()
            self.assertEqual(ra.collect(FakeClient(0), cache, output, "fixture", "1"), (3, 3))
            self.assertEqual(output.read_bytes(), previous)
            with self.assertRaises(ra.StopCollection):
                ra.collect(FakeClient(2, "2026-12-02"), cache, output, "fixture", "2", True)
            self.assertEqual(output.read_bytes(), previous)

    def test_key_and_budget_fail_closed(self):
        with self.assertRaises(ra.StopCollection):
            ra.Client(None, 1, 3, "fixture").get("API_GetGameList.php", i=21)
        with self.assertRaises(ra.StopCollection):
            ra.Client("fixture", 0, 3, "fixture").get("API_GetGameList.php", i=21)

    def test_wrong_console(self):
        client = FakeClient()
        with patch.object(client, "get", return_value=[dict(entry(1), ConsoleID=12)]):
            with self.assertRaises(ValueError):
                ra.list_games(client)

if __name__ == "__main__":
    unittest.main()
