#!/usr/bin/env python3
"""Append one benchmark result to a history file and rebuild the Markdown dashboard."""
import argparse
import json
import pathlib

BUDGETS = {  # metric: maximum allowed (from the TGF roadmap)
    "cpu_first_frame_ms": 150,
    "d3d11_first_frame_ms": 150,
    "library_size_kb": 3072,
}


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("result")
    p.add_argument("--dir", required=True)
    p.add_argument("--commit", default="local")
    p.add_argument("--library")
    args = p.parse_args()

    entry = json.loads(pathlib.Path(args.result).read_text(encoding="utf-8-sig"))
    entry["commit"] = args.commit[:7]
    if args.library:
        entry["library_size_kb"] = round(pathlib.Path(args.library).stat().st_size / 1024, 1)

    out = pathlib.Path(args.dir)
    out.mkdir(parents=True, exist_ok=True)
    history_file = out / "history.json"
    history = json.loads(history_file.read_text()) if history_file.exists() else []
    history.append(entry)
    history_file.write_text(json.dumps(history[-500:], indent=1) + "\n")

    keys = [k for k in entry if k not in ("commit", "weak")]
    lines = ["# TGF benchmark dashboard", "", "Newest first. Times in ms. Shared CI machines are noisy.", "",
             "| commit | " + " | ".join(keys) + " |", "|" + " --- |" * (len(keys) + 1)]
    for row in reversed(history[-30:]):
        lines.append("| " + " | ".join([row["commit"]] + [str(row.get(k, "")) for k in keys]) + " |")
    lines += ["", "## Latest against budgets", "", "| metric | value | budget | status |", "| --- | --- | --- | --- |"]
    for key, limit in BUDGETS.items():
        if key in entry:
            status = "pass" if entry[key] <= limit else "OVER"
            lines.append(f"| {key} | {entry[key]} | {limit} | {status} |")
    (out / "DASHBOARD.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
