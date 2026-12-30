import importlib.util
import os
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "prune_build_cache.py"
spec = importlib.util.spec_from_file_location("prune_build_cache", SCRIPT)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

NOW = 2_000_000_000
DAY = 86400


class PruneBuildCacheTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.cache = self.root / ".cache"

    def add(self, name, age_days):
        path = self.cache / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"12345")
        os.utime(path, (NOW - age_days * DAY,) * 2)
        return path

    def test_removes_only_unused_entries(self):
        old = self.add("AB/" + "ab" * 16, 8)
        recent = self.add("AB/" + "ac" * 16, 6)
        self.assertEqual(module.prune(self.cache, NOW), (1, 5))
        self.assertFalse(old.exists())
        self.assertTrue(recent.exists())

    def test_keeps_files_that_are_not_cache_entries(self):
        kept = [self.add(name, 99) for name in ("config", ".sconsign313.dblite", "AB/notes.txt", "src/" + "ab" * 16)]
        self.assertEqual(module.prune(self.cache, NOW), (0, 0))
        self.assertTrue(all(path.exists() for path in kept))

    def test_does_not_follow_linked_folders(self):
        target = self.add("../outside/" + "ab" * 16, 99)
        self.cache.mkdir(exist_ok=True)
        (self.cache / "AB").symlink_to(self.root / "outside")
        self.assertEqual(module.prune(self.cache, NOW), (0, 0))
        self.assertTrue(target.exists())

    def test_missing_cache(self):
        self.assertEqual(module.prune(self.cache, NOW), (0, 0))


if __name__ == "__main__":
    unittest.main()
