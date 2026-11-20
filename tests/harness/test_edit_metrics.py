"""Meaningful edit-count and reader regressions; no model/network calls."""
import json
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import unittest

import edit_metrics as metrics


def matrix_distance(a, b):
    grid = [[0] * (len(b) + 1) for _ in range(len(a) + 1)]
    for i in range(len(a) + 1):
        grid[i][0] = i
    for j in range(len(b) + 1):
        grid[0][j] = j
    for i in range(1, len(a) + 1):
        for j in range(1, len(b) + 1):
            grid[i][j] = min(grid[i - 1][j] + 1, grid[i][j - 1] + 1,
                             grid[i - 1][j - 1] + (a[i - 1] != b[j - 1]))
    return grid[-1][-1]


class EditMetricsTests(unittest.TestCase):
    def test_unicode_and_no_normalization(self):
        self.assertEqual(metrics.score("中文𠀀🙂", "中文𠀀🙂")["distance"], 0)
        self.assertEqual(metrics.score("🙂", "😀")["substitutions"], 1)
        self.assertEqual(metrics.score("e\u0301", "é")["distance"], 2)
        self.assertEqual(metrics.score("\ufeff甲", "甲")["deletions"], 1)

    def test_operation_directions_and_mixed_case(self):
        self.assertEqual(metrics.score("甲乙", "甲中乙")["insertions"], 1)
        self.assertEqual(metrics.score("甲中乙", "甲乙")["deletions"], 1)
        value = metrics.score("kitten", "sitting")
        self.assertEqual((value["distance"], value["substitutions"], value["insertions"], value["deletions"]), (3, 2, 1, 0))

    def test_empty_and_rate_above_one(self):
        self.assertEqual(metrics.score("", "")["cer"], 0)
        self.assertIsNone(metrics.score("", "甲乙")["cer"])
        self.assertEqual(metrics.score("甲乙", "")["deletions"], 2)
        self.assertEqual(metrics.score("甲", "乙丙丁")["cer"], 3)

    def test_small_random_against_full_matrix_and_count_invariants(self):
        rng = random.Random(317)
        for _ in range(150):
            a = "".join(rng.choices("甲乙🙂\r\n", k=rng.randrange(8)))
            b = "".join(rng.choices("甲乙🙂\r\n", k=rng.randrange(8)))
            value = metrics.score(a, b)
            self.assertEqual(value["distance"], matrix_distance(a, b))
            self.assertEqual(value["distance"], sum(value[k] for k in ("substitutions", "insertions", "deletions")))
            self.assertEqual(len(a), value["matches"] + value["substitutions"] + value["deletions"])
            self.assertEqual(len(b), value["matches"] + value["substitutions"] + value["insertions"])

    def test_budget_guard(self):
        with self.assertRaises(ValueError):
            metrics.score("甲" * 10, "乙" * 10, max_cells=50)
        with self.assertRaises(ValueError):
            metrics.score("", "", max_cells=0)

    def test_cli_bom_line_endings_and_overwrite_refusal(self):
        project = Path(__file__).resolve().parents[2]
        base = project / ".sandbox-test"
        self.assertTrue(base.resolve().is_relative_to(project.resolve()))
        base.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="edit-metrics-", dir=base) as name:
            folder = Path(name)
            self.assertTrue(folder.resolve().is_relative_to(base.resolve()))
            self.assertFalse(folder.is_symlink() or getattr(folder, "is_junction", lambda: False)())
            reference, hypothesis, out = folder / "ref.txt", folder / "hyp.txt", folder / "metrics.json"
            reference.write_bytes(b"\xef\xbb\xbfA\r\n")
            hypothesis.write_bytes(b"A\n")
            args = [sys.executable, "-B", metrics.__file__, "--reference", str(reference),
                    "--hypothesis", str(hypothesis), "--out", str(out)]
            done = subprocess.run(args, capture_output=True)
            self.assertEqual(done.returncode, 0, done.stderr)
            saved = out.read_bytes()
            value = json.loads(saved)
            self.assertEqual(value["distance"], 1)
            self.assertEqual(value["reference_characters"], 3)
            self.assertEqual(value["deletions"], 1)
            self.assertNotEqual(subprocess.run(args, capture_output=True).returncode, 0)
            self.assertEqual(out.read_bytes(), saved)
            self.assertEqual(reference.read_bytes(), b"\xef\xbb\xbfA\r\n")


if __name__ == "__main__":
    unittest.main()
