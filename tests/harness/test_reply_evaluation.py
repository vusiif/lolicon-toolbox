"""Native integration: acceptance stays identical for ambiguous references."""
from pathlib import Path
import tempfile
import unittest

import bridge
import common
import observed_bridge as observed
import reply_evaluation


def fixture(folder, raw):
    folder.mkdir()
    data = {"reference.raw": raw, "ground_truth.txt": raw.decode("gbk").encode("utf-8"),
            "damaged.txt": observed.per_byte(raw)}
    for name, value in data.items():
        (folder / name).write_bytes(value)
    bridge.write_json(folder / "manifest.json", {"schema": "observed-per-byte-v1", "encoding": "gb18030",
        "work": {"id": folder.name}, "files": {name: observed.sha(value) for name, value in data.items()}})


class GuardedReplyIntegrationTests(unittest.TestCase):
    def test_real_native_guard_is_independent_of_which_valid_reference_is_correct(self):
        base = common.ROOT / ".sandbox-test"
        self.assertTrue(base.resolve().is_relative_to(common.ROOT.resolve()))
        base.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="guarded-reply-", dir=base) as name:
            root = Path(name)
            self.assertTrue(root.resolve().is_relative_to(base.resolve()))
            self.assertFalse(root.is_symlink() or getattr(root, "is_junction", lambda: False)())
            # Both valid GBK references yield the very same observed UTF-8
            # survivor plus replacement character. No model/API is involved.
            fixture(root / "a", bytes.fromhex("E4 B8 B0 AE"))
            fixture(root / "b", bytes.fromhex("E4 B8 B0 AF"))
            self.assertEqual((root / "a/damaged.txt").read_bytes(), (root / "b/damaged.txt").read_bytes())
            self.assertNotEqual((root / "a/ground_truth.txt").read_bytes(), (root / "b/ground_truth.txt").read_bytes())
            prepared = observed.prepare(root / "a", root / "probe")
            jobs = bridge.jobs(prepared)
            self.assertTrue(jobs, "Synthetic fixture must contain a genuine native partial slot")
            picks = {slot: choices[0] for slot, choices in jobs[0]["options"].items()}
            first = reply_evaluation.evaluate(root / "a", 0, picks, root / "result-a")
            second = reply_evaluation.evaluate(root / "b", 0, picks, root / "result-b")
            for name in ("open-accepted-picks.json", "fills.json", "repaired.txt"):
                self.assertEqual((root / "result-a" / name).read_bytes(), (root / "result-b" / name).read_bytes())
            self.assertEqual(first["guard"], second["guard"])
            self.assertEqual(first["unrequested_changes"], 0)
            self.assertEqual(second["unrequested_changes"], 0)
            with self.assertRaises(ValueError):
                reply_evaluation.evaluate(root / "a", 0, picks, root / "result-a")


if __name__ == "__main__":
    unittest.main()
