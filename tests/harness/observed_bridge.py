"""Offline ingestion of observed per-byte damage; never regenerates the input.

Commands: index --reference FILE --observed FILE --out index.json;
extract --index index.json --work work-001 --out CASE;
export --case CASE --job-index 0 --out RUN;
score --out RUN --reply reply.json --source BACKEND.
Only RUN/public/request.json is a model request. All other files stay local.
"""
import argparse
import codecs
import hashlib
import json
from pathlib import Path
import re
import shutil

import batch_bridge
import bridge
import common
import run


codecs.register_error("observed_per_byte", lambda error: ("\ufffd", error.start + 1))
FILES = ("reference.raw", "ground_truth.txt", "damaged.txt")


def per_byte(raw):
    return raw.decode("utf-8", "observed_per_byte").encode("utf-8")


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def load(path):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def fresh(path):
    if path.exists():
        raise ValueError(f"Refusing to overwrite {path}")


def group(text):
    return sha(re.sub(r"\s+", "", text).encode("utf-8"))


def compatible(truth, raw):
    try:
        return truth.encode("gbk") == raw
    except UnicodeEncodeError:
        return False


def index_pair(reference, observed, encoding="gb18030"):
    reference, observed = reference.resolve(), observed.resolve()
    raw, saved = reference.read_bytes(), observed.read_bytes()
    truth = raw.decode(encoding)
    if truth.encode(encoding) != raw or per_byte(raw) != saved:
        raise ValueError("Pair is not a roundtrip reference with observed per-byte UTF-8 damage")
    # LF cannot occur inside a GBK/GB18030 multibyte character. Other Unicode
    # line separators must not change byte offsets.
    source_lines = raw.split(b"\n")
    source_lines = [line + b"\n" for line in source_lines[:-1]] + source_lines[-1:]
    saved_lines = saved.split(b"\n")
    saved_lines = [line + b"\n" for line in saved_lines[:-1]] + saved_lines[-1:]
    if len(source_lines) != len(saved_lines):
        raise ValueError("Line count mismatch")
    texts, ref_offsets, obs_offsets = [], [0], [0]
    for original, damaged in zip(source_lines, saved_lines):
        if per_byte(original) != damaged:
            raise ValueError("Line boundary is not independently reproducible")
        texts.append(original.decode(encoding))
        ref_offsets.append(ref_offsets[-1] + len(original))
        obs_offsets.append(obs_offsets[-1] + len(damaged))
    headers = []
    for line, text in enumerate(texts):
        author = re.fullmatch(r"\s*作者[：:]\s*(\S.*?)\s*", text)
        if not author:
            continue
        title_line = line - 1
        while title_line >= 0 and not texts[title_line].strip():
            title_line -= 1
        if title_line < 0 or len(texts[title_line].strip()) > 120:
            raise ValueError("Author header lacks a short preceding title")
        headers.append((title_line, line, texts[title_line].strip(), author[1]))
    works = []
    for n, (_, line, title, author) in enumerate(headers):
        start, end = line + 1, headers[n + 1][0] if n + 1 < len(headers) else len(texts)
        if end < start:
            raise ValueError("Overlapping work headers")
        body = raw[ref_offsets[start]:ref_offsets[end]]
        text = body.decode(encoding)
        works.append({"id": f"work-{n + 1:03d}", "title": title, "author": author,
                      "author_group": group(author), "work_group": group(author + "\0" + title),
                      "reference_range": [ref_offsets[start], ref_offsets[end]],
                      "observed_range": [obs_offsets[start], obs_offsets[end]],
                      "characters": len(text), "gbk_compatible": compatible(text, body),
                      "split": "unassigned", "boundary_reviewed": False})
    if not works:
        raise ValueError("No author headers found")
    return {"schema": "observed-per-byte-v1", "reference": str(reference),
            "observed": str(observed), "encoding": encoding,
            "reference_sha256": sha(raw), "observed_sha256": sha(saved), "works": works}


def extract(index, work_id, out):
    fresh(out)
    raw, saved = Path(index["reference"]).read_bytes(), Path(index["observed"]).read_bytes()
    if sha(raw) != index["reference_sha256"] or sha(saved) != index["observed_sha256"]:
        raise ValueError("Indexed source changed")
    work = next((w for w in index["works"] if w["id"] == work_id), None)
    if work is None:
        raise ValueError("Unknown work ID")
    b, e = work["reference_range"]
    x, y = work["observed_range"]
    body, damaged = raw[b:e], saved[x:y]
    truth = body.decode(index["encoding"])
    if not compatible(truth, body) or per_byte(body) != damaged:
        raise ValueError("Work is not a strictly GBK-compatible observed case")
    payload = dict(zip(FILES, (body, truth.encode("utf-8"), damaged)))
    out.mkdir(parents=True)
    for name, value in payload.items():
        (out / name).write_bytes(value)
    bridge.write_json(out / "manifest.json", {
        "schema": index["schema"], "encoding": index["encoding"], "work": work,
        "reference_sha256": index["reference_sha256"], "observed_sha256": index["observed_sha256"],
        "files": {name: sha(value) for name, value in payload.items()}})


def verify_case(case):
    meta = load(case / "manifest.json")
    if meta["schema"] != "observed-per-byte-v1" or set(meta["files"]) != set(FILES):
        raise ValueError("Unsupported case manifest")
    payload = {name: (case / name).read_bytes() for name in FILES}
    if any(sha(value) != meta["files"][name] for name, value in payload.items()):
        raise ValueError("Case file hash mismatch")
    raw, truth, damaged = (payload[name] for name in FILES)
    text = truth.decode("utf-8")
    if (not text or text.startswith("\ufeff") or raw.decode(meta["encoding"]) != text
            or not compatible(text, raw) or per_byte(raw) != damaged):
        raise ValueError("Case reference/observed relation changed")
    return meta


def prepare(case, work):
    meta = verify_case(case)
    work.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(case / "ground_truth.txt", work / "truth.txt")
    shutil.copyfile(case / "damaged.txt", work / "damaged.txt")
    if common.tool("validate", work / "truth.txt", work / "damaged.txt").strip() not in (
            "consistent (per-byte)", "consistent (either replacement)"):
        raise ValueError("Native validation failed")
    units = common.jsonl(common.tool("candidates", work / "damaged.txt", 0, 1, 8))
    draft = common.draft(work / "damaged.txt")
    if (len(draft["items"]) != len(common.read(work / "truth.txt"))
            or any(draft["unit_of"][i] != u["id"] for u in units for i in range(u["begin"], u["end"]))):
        raise ValueError("Native draft does not align with observed reference")
    return {"name": meta["work"]["id"], "work": work, "damaged": work / "damaged.txt",
            "truth_path": work / "truth.txt", "units": units}


def export(case, out, job_index):
    fresh(out)
    verify_case(case)
    if job_index < 0:
        raise ValueError("job-index must be nonnegative")
    target = out / "private" / "case"
    target.mkdir(parents=True)
    for name in (*FILES, "manifest.json"):
        shutil.copyfile(case / name, target / name)
    prepared = prepare(target, out / "private" / "doc")
    jobs = bridge.jobs(prepared)
    if job_index >= len(jobs):
        raise ValueError(f"job-index must be below {len(jobs)}")
    request = out / "public" / "request.json"
    bridge.write_json(request, {"messages": jobs[job_index]["messages"]})
    baseline = out / "baseline"
    baseline.mkdir()
    bridge.write_json(baseline / "metrics.json", common.score(prepared, {}, baseline))
    bridge.write_json(out / "private" / "manifest.json", {
        "experiment": "observed-e3", "job_index": job_index, "available_windows": len(jobs),
        "case_sha256": bridge.digest(target / "manifest.json"),
        "request_sha256": bridge.digest(request),
        "sources": {name: bridge.digest(Path(__file__).with_name(name)) for name in (
            "observed_bridge.py", "common.py", "run.py", "bridge.py", "batch_bridge.py")},
        "tool_sha256": bridge.digest(common.BUILD / "LossyGbkTool.exe")})
    return {"windows": len(jobs), "selected_slots": len(jobs[job_index]["ids"])}


def score(out, reply, source, model):
    fresh(out / "results")
    meta = load(out / "private" / "manifest.json")
    case = out / "private" / "case"
    if (bridge.digest(case / "manifest.json") != meta["case_sha256"]
            or bridge.digest(common.BUILD / "LossyGbkTool.exe") != meta["tool_sha256"]
            or any(bridge.digest(Path(__file__).with_name(name)) != value for name, value in meta["sources"].items())):
        raise ValueError("Case, tool or scoring source changed since export")
    prepared = prepare(case, out / "private" / "doc")
    job = bridge.jobs(prepared)[meta["job_index"]]
    request = out / "public" / "request.json"
    if bridge.digest(request) != meta["request_sha256"] or load(request) != {"messages": job["messages"]}:
        raise ValueError("Exported request changed")
    response = load(reply)
    packet = {"jobs": [{"id": "0", "messages": job["messages"]}]}
    picks = batch_bridge.validate(packet, {"jobs": {"0": response}}, [job], "e3")
    result = out / "results"
    result.mkdir()
    shutil.copyfile(reply, result / "response.json")
    fills, stats = run.score_picks(prepared, picks, [job], result)
    metrics = common.score(prepared, fills, result)
    sample = batch_bridge.partial_sample_metrics(prepared, picks, result)
    if sample["unrequested_changes"]:
        raise ValueError("Application changed unrequested positions; result rejected")
    metrics.update(stats, **sample, experiment="observed-e3", source=source, model=model,
                   request_sha256=meta["request_sha256"], response_sha256=bridge.digest(reply))
    bridge.write_json(result / "metrics.json", metrics)
    return metrics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("index")
    p.add_argument("--reference", type=Path, required=True)
    p.add_argument("--observed", type=Path, required=True)
    p.add_argument("--encoding", default="gb18030")
    p = sub.add_parser("extract")
    p.add_argument("--index", type=Path, required=True)
    p.add_argument("--work", required=True)
    p = sub.add_parser("export")
    p.add_argument("--case", type=Path, required=True)
    p.add_argument("--job-index", type=int, default=0)
    p = sub.add_parser("score")
    p.add_argument("--reply", type=Path, required=True)
    p.add_argument("--source", required=True)
    p.add_argument("--model", default="unknown")
    for p in sub.choices.values():
        p.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.command == "index":
            fresh(args.out)
            data = index_pair(args.reference, args.observed, args.encoding)
            bridge.write_json(args.out, data)
            result = {"works": len(data["works"]), "compatible": sum(w["gbk_compatible"] for w in data["works"])}
        elif args.command == "extract":
            extract(load(args.index), args.work, args.out)
            result = {"case": str(args.out)}
        elif args.command == "export":
            result = export(args.case, args.out, args.job_index)
        else:
            result = score(args.out, args.reply, args.source, args.model)
        print(json.dumps(result, ensure_ascii=False, indent=2))
    except (ValueError, KeyError, OSError, IndexError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
