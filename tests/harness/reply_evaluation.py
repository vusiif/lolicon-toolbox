"""Apply listed E3 picks through the existing reference-blind exact guard."""
from pathlib import Path

import batch_bridge
import bridge
import common
import observed_bridge


def evaluate(case, job_index, picks, out, source="cached-guarded-reply"):
    """Only damaged text, choices, proposals and actual baseline guide changes.

    Case/reference verification is input validation. Reference correctness is
    measured after the acceptance guard and never selects retained proposals.
    This fixed-position track requires aligned cases; use edit_metrics for
    whole-text outputs with length changes instead.
    """
    case, out = Path(case), Path(out)
    observed_bridge.fresh(out)
    prepared = observed_bridge.prepare(case, out / "doc")
    job = bridge.jobs(prepared)[job_index]
    packet = {"jobs": [{"id": "0", "messages": job["messages"]}]}
    proposals = batch_bridge.validate(packet, {"jobs": {"0": {"picks": picks}}}, [job], "e3")
    bridge.write_json(out / "reply.json", {"picks": picks})
    fills, guard = batch_bridge.guard_open_fills(prepared, proposals, out)
    # Everything above determines acceptance without reference-correct counts.
    metrics = common.score(prepared, fills, out)
    sample = batch_bridge.partial_sample_metrics(prepared, proposals, out)
    before, after = common.read(out / "open-baseline.txt"), common.read(out / "repaired.txt")
    accepted = {int(k): v for k, v in observed_bridge.load(out / "open-accepted-picks.json").items()}
    if len(before) != len(after) or any(after[i] != accepted.get(i, char) for i, char in enumerate(before)):
        raise ValueError("Guarded application does not match accepted changes")
    if sample["unrequested_changes"]:
        raise ValueError("Guarded application changed unrequested positions")
    metrics.update(sample, guard=guard, source=source, model="unknown",
                   acceptance_uses_reference=False, track="guarded-listed-E3")
    bridge.write_json(out / "metrics.json", metrics)
    return metrics
