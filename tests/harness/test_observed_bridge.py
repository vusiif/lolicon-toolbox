"""Integrity and boundary regressions for saved editor damage."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import observed_bridge as observed


class ObservedTests(unittest.TestCase):
    def setUp(self):
        root = observed.common.ROOT / ".sandbox-test"
        root.mkdir(exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(prefix="observed-", dir=root)
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def pair(self, text):
        raw = text.encode("gb18030")
        reference, damaged = self.root / "source.raw", self.root / "saved.txt"
        reference.write_bytes(raw)
        damaged.write_bytes(observed.per_byte(raw))
        return reference, damaged

    def test_exact_slices_mixed_newlines_and_grouping(self):
        reference, saved = self.pair("前言\r\n标题甲\r\n作者：张 三\r\n正文中\r\n短行\n标题乙\n作者：张三\n正文乙")
        index = observed.index_pair(reference, saved)
        self.assertEqual(len(index["works"]), 2)
        self.assertEqual(index["works"][0]["author_group"], index["works"][1]["author_group"])
        case = self.root / "case"
        observed.extract(index, "work-001", case)
        self.assertEqual((case / "reference.raw").read_bytes(), "正文中\r\n短行\n".encode("gbk"))
        x, y = index["works"][0]["observed_range"]
        self.assertEqual((case / "damaged.txt").read_bytes(), saved.read_bytes()[x:y])
        observed.verify_case(case)
        with self.assertRaises(ValueError):
            observed.extract(index, "work-001", case)

    def test_default_replace_is_rejected(self):
        reference, saved = self.pair("标题\n作者：甲\n中文字")
        raw = reference.read_bytes() + b"\xe4\xb8"
        # The appended pair is itself a valid GBK character.
        reference.write_bytes(raw)
        saved.write_bytes(raw.decode("utf-8", "replace").encode("utf-8"))
        with self.assertRaises(ValueError):
            observed.index_pair(reference, saved)

    def test_source_and_case_tampering(self):
        reference, saved = self.pair("标题\n作者：甲\n正文")
        index = observed.index_pair(reference, saved)
        case = self.root / "case"
        observed.extract(index, "work-001", case)
        (case / "damaged.txt").write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "hash"):
            observed.verify_case(case)
        reference.write_bytes(reference.read_bytes() + b"x")
        with self.assertRaisesRegex(ValueError, "source changed"):
            observed.extract(index, "work-001", self.root / "other")

    def test_non_gbk_body_is_not_normalized(self):
        reference, saved = self.pair("标题\n作者：甲\n正文😀")
        index = observed.index_pair(reference, saved)
        self.assertFalse(index["works"][0]["gbk_compatible"])
        with self.assertRaisesRegex(ValueError, "GBK-compatible"):
            observed.extract(index, "work-001", self.root / "case")
        self.assertFalse((self.root / "case").exists())

    def test_prepare_never_calls_damage(self):
        reference, saved = self.pair("标题\n作者：甲\n中文")
        case = self.root / "case"
        observed.extract(observed.index_pair(reference, saved), "work-001", case)
        calls = []
        def tool(command, *args):
            calls.append(command)
            self.assertNotEqual(command, "damage")
            return "consistent (per-byte)" if command == "validate" else ""
        with patch.object(observed.common, "tool", side_effect=tool), patch.object(
                observed.common, "draft", return_value={"items": ["中", "文"], "unit_of": [0, 0]}):
            prepared = observed.prepare(case, self.root / "work")
        self.assertEqual(calls, ["validate", "candidates"])
        self.assertEqual(prepared["damaged"].read_bytes(), (case / "damaged.txt").read_bytes())

    def test_missing_title_fails(self):
        reference, saved = self.pair("\r\n作者：甲\n正文")
        with self.assertRaisesRegex(ValueError, "title"):
            observed.index_pair(reference, saved)


if __name__ == "__main__":
    unittest.main()
