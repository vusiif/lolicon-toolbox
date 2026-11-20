"""Unicode edit-distance scoring for outputs whose length can change.

This is a separate whole-text track, not partial-slot accuracy. No whitespace,
punctuation, replacement symbols, or Unicode forms are normalized. The CLI
reads UTF-8 with an optional initial BOM and preserves actual line endings.
"""
import argparse
import hashlib
import json
from pathlib import Path

MAX_CELLS = 25_000_000


def score(reference, hypothesis, max_cells=MAX_CELLS):
    """Unit-cost Levenshtein distance and one deterministic optimal alignment.

    Counts refer to converting reference into hypothesis. Ties prefer the
    diagonal (match/substitution), then deletion, then insertion. Memory is
    linear in hypothesis length; time is quadratic, so compare per work.
    CER may exceed 1. For an empty reference and nonempty hypothesis CER is
    undefined (None), while distance and insertion count remain defined.
    """
    if not isinstance(reference, str) or not isinstance(hypothesis, str):
        raise TypeError("Reference and hypothesis must be strings")
    if max_cells is not None and max_cells < 1:
        raise ValueError("max_cells must be positive or None")
    n, m = len(reference), len(hypothesis)
    if reference == hypothesis:
        distance = substitutions = insertions = deletions = 0
    elif not n:
        distance, substitutions, insertions, deletions = m, 0, m, 0
    elif not m:
        distance, substitutions, insertions, deletions = n, 0, 0, n
    else:
        if max_cells is not None and n * m > max_cells:
            raise ValueError("Comparison exceeds max_cells; split into works or explicitly raise the budget")
        # Cell: (distance, substitutions, insertions, deletions).
        previous = [(j, 0, j, 0) for j in range(m + 1)]
        for i, source in enumerate(reference, 1):
            current = [(i, 0, 0, i)]
            for j, target in enumerate(hypothesis, 1):
                diagonal = previous[j - 1]
                if source == target:
                    best = diagonal
                else:
                    best = (diagonal[0] + 1, diagonal[1] + 1, diagonal[2], diagonal[3])
                    deletion = previous[j]
                    if deletion[0] + 1 < best[0]:
                        best = (deletion[0] + 1, deletion[1], deletion[2], deletion[3] + 1)
                    insertion = current[j - 1]
                    if insertion[0] + 1 < best[0]:
                        best = (insertion[0] + 1, insertion[1], insertion[2] + 1, insertion[3])
                current.append(best)
            previous = current
        distance, substitutions, insertions, deletions = previous[-1]
    matches = n - substitutions - deletions
    return {"unit": "unicode_codepoints", "normalization": "none",
            "reference_characters": n, "hypothesis_characters": m,
            "distance": distance, "substitutions": substitutions,
            "insertions": insertions, "deletions": deletions, "matches": matches,
            "cer": distance / n if n else (0.0 if not m else None)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--hypothesis", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--max-cells", type=int, default=MAX_CELLS)
    args = parser.parse_args()
    try:
        if args.out.exists():
            raise ValueError("Output exists; refusing to overwrite")
        reference, hypothesis = args.reference.read_bytes(), args.hypothesis.read_bytes()
        metrics = score(reference.decode("utf-8-sig"), hypothesis.decode("utf-8-sig"), args.max_cells)
        metrics.update(reader="UTF-8, optional initial BOM removed; byte line endings preserved",
                       reference_sha256=hashlib.sha256(reference).hexdigest(),
                       hypothesis_sha256=hashlib.sha256(hypothesis).hexdigest())
        args.out.parent.mkdir(parents=True, exist_ok=True)
        with args.out.open("x", encoding="utf-8") as stream:
            json.dump(metrics, stream, ensure_ascii=False, indent=2, allow_nan=False)
        print(json.dumps(metrics, ensure_ascii=False, allow_nan=False))
    except (ValueError, OSError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
