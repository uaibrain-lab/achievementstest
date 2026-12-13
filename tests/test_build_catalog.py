import importlib.util
import unittest
from pathlib import Path
spec = importlib.util.spec_from_file_location("catalog", Path(__file__).resolve().parents[1] / "tools/build_catalog.py")
catalog = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalog)

class CatalogTests(unittest.TestCase):
    def test_allowlist_and_determinism(self):
        raw = {"ID": 7, "ConsoleID": 21, "Title": "Test", "Achievements": {
            "12": {"ID": 12, "Title": "Trophy", "Description": "Test",
                   "Points": 5, "MemAddr": "not authorized", "BadgeName": "not imported"}}}
        game = catalog.normalize_ra(raw, "ps2")
        game["aliases"] = [{"kind": "ra-hash", "value": "A"*32}]
        self.assertEqual(game["definitions"][0]["id"], "ra:12")
        self.assertNotIn("MemAddr", game["definitions"][0])
        self.assertNotIn("BadgeName", game["definitions"][0])
        a = catalog.encode_package([game], "retroachievements", "fixture", "1")
        self.assertEqual(a, catalog.encode_package([game], "retroachievements", "fixture", "1"))
        self.assertTrue(a.startswith(b"ARARA-CATALOG-1\n"))
        self.assertTrue(a.endswith(b"END\n"))
        self.assertNotIn(b"not authorized".hex().encode(), a)
        self.assertIn(("a"*32).encode().hex().encode(), a)

    def test_duplicate_and_invalid(self):
        game = {"id": "ps2:a", "platform": "ps2", "title": "A", "aliases": []}
        with self.assertRaises(ValueError):
            catalog.encode_package([game, game], "fixture", "fixture", "1")
        with self.assertRaises(ValueError):
            catalog.alias("ra-hash", "no")
        with self.assertRaises(ValueError):
            catalog.number(True)
        with self.assertRaises(ValueError):
            catalog.normalize_ra({"ConsoleID": 1}, "ps2")

if __name__ == "__main__":
    unittest.main()
