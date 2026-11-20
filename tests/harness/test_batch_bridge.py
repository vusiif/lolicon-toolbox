"""Regressions for E4 frozen-span acceptance and subset scoring (no API)."""
import json
import pathlib
import tempfile
import types
import unittest
from unittest.mock import patch

import batch_bridge


class E4BridgeTests(unittest.TestCase):
    def test_open_validation_allows_unlisted_but_requires_two_byte_gbk(self):
        packet = {"jobs": [{"id": "0", "messages": []}]}
        jobs = [{"ids": {"1": 7}, "options": {"1": "甲乙"}}]
        response = {"jobs": {"0": {"picks": {"1": "丙"}}}}
        with self.assertRaises(ValueError):
            batch_bridge.validate(packet, response, jobs, "e3")
        self.assertEqual(batch_bridge.validate(packet, response, jobs, "e3-open"), {7: "丙"})
        for bad in ("A", "😀", "□", "甲乙"):
            response["jobs"]["0"]["picks"]["1"] = bad
            with self.assertRaises(ValueError):
                batch_bridge.validate(packet, response, jobs, "e3-open")

    def test_open_guard_withdraws_rewritten_span_without_reading_truth(self):
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as temporary:
            result = pathlib.Path(temporary)
            prepared = {"damaged": result / "damaged.txt", "units": [
                {"id": 1, "begin": 0, "end": 2}, {"id": 2, "begin": 2, "end": 4}]}

            def apply(command, damaged, fills, output):
                proposed = json.loads(fills.read_text(encoding="utf-8"))
                spans = {"1": "甲□", "2": "乙□"}
                spans.update(proposed)
                text = "".join(spans[k] for k in sorted(spans))
                output.write_text(text.replace("改", "坏"), encoding="utf-8")
                return ""

            with patch.object(batch_bridge.common, "tool", side_effect=apply):
                fills, stats = batch_bridge.guard_open_fills(prepared, {0: "改", 2: "新"}, result)
            self.assertEqual(fills, {2: "新□"})
            self.assertEqual(stats["open_accepted_slots"], 1)
            self.assertEqual(stats["open_rejected_slots"], 1)
            self.assertEqual(stats["open_apply_attempts"], 2)

    def test_open_guard_uses_empty_fill_when_every_proposal_is_rejected(self):
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as temporary:
            result = pathlib.Path(temporary)
            prepared = {"damaged": result / "damaged.txt", "units": [{"id": 1, "begin": 0, "end": 2}]}
            seen = []

            def apply(command, damaged, fills, output):
                proposed = json.loads(fills.read_text(encoding="utf-8"))
                seen.append(proposed)
                # Empty replay is stable, but explicitly guiding the old baseline
                # is not: this reproduces the newly found native failure.
                text = "甲□" if not proposed else "坏□" if proposed["1"] == "改□" else "乙□"
                output.write_text(text, encoding="utf-8")
                return ""

            with patch.object(batch_bridge.common, "tool", side_effect=apply):
                fills, stats = batch_bridge.guard_open_fills(prepared, {0: "改"}, result)
            self.assertEqual(fills, {})
            self.assertEqual(stats["open_accepted_slots"], 0)
            self.assertEqual(seen[-1], {})
            self.assertNotIn({"1": "甲□"}, seen)

    def test_partial_audit_separates_raw_choice_from_applied_and_outside_changes(self):
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as temporary:
            result = pathlib.Path(temporary)
            truth = result / "truth.txt"
            truth.write_text("丁乙丙", encoding="utf-8")
            (result / "repaired.txt").write_text("戊改丙", encoding="utf-8")
            prepared = {"truth_path": truth, "damaged": result / "damaged.txt"}

            def local_replay(command, damaged, fills, output):
                self.assertEqual(json.loads(fills.read_text(encoding="utf-8")), {})
                output.write_text("甲乙丙", encoding="utf-8")
                return ""

            with patch.object(batch_bridge.common, "tool", side_effect=local_replay):
                metrics = batch_bridge.partial_sample_metrics(prepared, {0: "丁"}, result)
            self.assertEqual(metrics["selected_partial_raw_right"], 1)
            self.assertEqual(metrics["selected_partial_after_right"], 0)
            self.assertEqual(metrics["selected_partial_rewritten"], 1)
            self.assertEqual(metrics["unrequested_changes"], 1)

    def test_solver_rewrite_rejected_and_next_trial_rechecked(self):
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as temporary:
            result = pathlib.Path(temporary)
            prepared = {"damaged": result / "damaged.txt",
                        "units": [{"id": 8, "begin": 0, "end": 3}]}
            accept, state = batch_bridge.exact_trial_acceptor(prepared, result)

            def apply(command, damaged, fills, output):
                proposed = json.loads(fills.read_text(encoding="utf-8"))["8"]
                # Reproduces the discovered behavior: guided application rewrites
                # an existing partial character even though only lost slots changed.
                applied = "型创新" if proposed == "和创新" else proposed
                output.write_text(applied, encoding="utf-8")
                return ""

            with patch.object(batch_bridge.common, "tool", side_effect=apply) as tool:
                first = {8: "和创新"}
                self.assertFalse(accept(8, first))
                self.assertFalse(accept(8, first))
                self.assertEqual(tool.call_count, 1)
                self.assertTrue(accept(8, {8: "和进步"}))
                self.assertEqual(tool.call_count, 2)
            self.assertEqual(state["trials"], 2)

    def test_subset_counts_exclude_unasked_slots_and_partial_spans(self):
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as temporary:
            result = pathlib.Path(temporary)
            truth = result / "truth.txt"
            truth.write_text("甲乙丙丁", encoding="utf-8")
            (result / "repaired.txt").write_text("甲□丙丁", encoding="utf-8")
            prepared = {"truth_path": truth, "units": [
                {"begin": 0, "end": 2, "lost": 2, "evidence": "UU"},
                {"begin": 3, "end": 4, "lost": 1, "evidence": "U"}]}
            config = types.SimpleNamespace(lost_min=1, lost_max=2)
            with patch.object(batch_bridge.run, "base_text", return_value="□□丙□"):
                metrics = batch_bridge.lost_sample_metrics(prepared, {0: ["甲"]}, config, result)
            self.assertEqual(metrics["selected_lost_slots"], 1)
            self.assertEqual(metrics["selected_lost_after_right"], 1)
            self.assertEqual(metrics["selected_target_spans"], 1)
            self.assertEqual(metrics["selected_complete_target_spans"], 0)


if __name__ == "__main__":
    unittest.main()
