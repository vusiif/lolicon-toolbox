"""Offline E3 exchange for AGY: export one request, then score its reply locally.

Only public/request.json should reach the model. Keep private/ and results/
local: they contain reference text and evaluation results. No API is called.

    python tests/harness/bridge.py export --doc <name> --out <new-directory>
    python tests/harness/bridge.py score --out <directory> --reply <reply.txt> --source agy-cli
"""
import argparse
import datetime
import hashlib
import json
import pathlib
import types

import common
import run


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prepare(out, doc):
    source = run.CORPUS / doc
    if source.parent != run.CORPUS or not (source / "ground_truth.txt").is_file():
        raise ValueError("Select an existing corpus document by directory name")
    return common.prepare(source, out / "private" / "doc")


def jobs(prepared):
    return run.e3_jobs(prepared, types.SimpleNamespace(
        options=20, slot="guess", no_glossary=False, window=40, context=40))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    export = sub.add_parser("export")
    export.add_argument("--doc", required=True)
    export.add_argument("--job-index", type=int, default=0)
    export.add_argument("--out", required=True)
    score = sub.add_parser("score")
    score.add_argument("--out", required=True)
    score.add_argument("--reply", required=True, help="UTF-8 text containing the model's picks JSON")
    score.add_argument("--source", required=True, help="Observed backend, e.g. agy-cli; never label this DeepSeek")
    score.add_argument("--model", default="unknown", help="Only use a model ID actually reported by the backend")
    args = parser.parse_args()
    out = pathlib.Path(args.out).resolve()
    request = out / "public" / "request.json"
    manifest = out / "private" / "manifest.json"
    if args.command == "export":
        if out.exists():
            parser.error("Output directory already exists; use a new directory")
        if args.job_index < 0:
            parser.error("job-index must be nonnegative")
        prepared = prepare(out, args.doc)
        all_jobs = jobs(prepared)
        if args.job_index >= len(all_jobs):
            parser.error(f"job-index must be below {len(all_jobs)}")
        job = all_jobs[args.job_index]
        write_json(request, {"messages": job["messages"]})
        write_json(manifest, {"doc": args.doc, "job_index": args.job_index,
                              "request_sha256": digest(request), "experiment": "e3-single-window",
                              "exported_at": datetime.datetime.now(datetime.timezone.utc).isoformat()})
        print(json.dumps({"request": str(request), "label": job["label"],
                          "slots": len(job["ids"]), "full_requests": len(all_jobs)}, ensure_ascii=False))
        return

    metadata = json.loads(manifest.read_text(encoding="utf-8"))
    if digest(request) != metadata["request_sha256"]:
        parser.error("Exported request changed; refusing to score")
    result = out / "results"
    if result.exists():
        parser.error("Results already exist; refusing to overwrite")
    prepared = prepare(out, metadata["doc"])
    job = jobs(prepared)[metadata["job_index"]]
    if json.loads(request.read_text(encoding="utf-8")) != {"messages": job["messages"]}:
        parser.error("Current corpus/tool output differs from the exported request")
    content = common.read(pathlib.Path(args.reply))
    picks = common.parse_picks(content)
    if picks is None or set(picks) != set(job["ids"]):
        parser.error("Reply must contain exactly one character for every exported slot")
    if any(picks[key] not in job["options"][key] for key in picks):
        parser.error("Reply contains a character outside the exported choices")
    result.mkdir(parents=True)
    (result / "response.txt").write_text(content, encoding="utf-8")
    mapped = {job["ids"][key]: char for key, char in picks.items()}
    fills, stats = run.score_picks(prepared, mapped, [job], result)
    metrics = common.score(prepared, fills, result)
    metrics.update(stats, source=args.source, model=args.model,
                   experiment="e3-single-window", label=job["label"],
                   scored_at=datetime.datetime.now(datetime.timezone.utc).isoformat(),
                   request_sha256=metadata["request_sha256"],
                   response_sha256=digest(result / "response.txt"))
    write_json(result / "metrics.json", metrics)
    print(json.dumps(metrics, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
