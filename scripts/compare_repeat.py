"""Compare a new, separately timed repeat with the reported observations.
Do not pool or overwrite the original pass times. Use --same-build for the original ABI,
library versions and compiler settings when checking retained bytes and compressed sizes.
"""

import argparse
import csv
import hashlib
import json
from collections import defaultdict
from pathlib import Path
from statistics import median

p = argparse.ArgumentParser()
p.add_argument("repeat", type=Path, help="Folder with six new CSV logs.")
p.add_argument("--same-build", action="store_true")
p.add_argument("--report", type=Path, help="Optional new JSON file for the comparison.")
args = p.parse_args()
if not __debug__:
    raise RuntimeError("Assertions are required.")
base = Path(__file__).resolve().parents[1] / "results"
if args.repeat.resolve() == base.resolve():
    raise ValueError("Specify a second measurement directory.")


def load(f):
    with f.open(encoding="utf-8-sig", newline="") as h:
        return list(csv.DictReader(h))


def dig(f):
    with f.open("rb") as h:
        return hashlib.file_digest(h, "sha256").hexdigest()


result = {
    "scope": "Independent rerun of all six supplementary workloads. Time is excluded from the equality test.",
    "configuration": "same-build" if args.same_build else "portable",
    "files": {},
}


def sweep(data):
    groups = defaultdict(int)
    for row in data:
        groups[row["key"], int(row["round"]), row["method"]] += int(row["ns"])
    out = {}
    for key in ["grid10", "wave10", "market10"]:
        ratios = [groups[key, r, "Patch"] / groups[key, r, "Fast"] for r in range(6)]
        out[key] = {
            "paired_ratios": ratios,
            "rounds_faster": sum(v < 1 for v in ratios),
            "median_percent_saved": 100 * (1 - median(ratios)),
        }
    return out


total = 0
for name in ["proof", "space", "real", "sql", "runs", "frames"]:
    f = base / (name + ".csv")
    g = args.repeat / f.name
    x, y = load(f), load(g)
    assert len(x) == len(y) and len(x) > 0 and x[0].keys() == y[0].keys(), name
    skipped = {"ns"}
    if not args.same_build:
        skipped.update({"vector_bytes", "zbytes", "stored_bytes"})
    compare = sorted(set(x[0]) - skipped)
    different = 0
    for i, (a, b) in enumerate(zip(x, y), 1):
        for k in compare:
            if k == "threshold":
                assert float(a[k]) == float(b[k]), (name, i, k, a[k], b[k])
            else:
                assert a[k] == b[k], (name, i, k, a[k], b[k])
        if a["ns"] != b["ns"]:
            different += 1
        assert int(b["ns"]) >= 0
    if name == "real":
        result["paired_sweep_savings"] = {"original": sweep(x), "repeat": sweep(y)}
    total += len(x)
    result["files"][name] = {
        "reported_sha256": dig(f),
        "repeat_sha256": dig(g),
        "rows": len(x),
        "equal_fields": compare,
        "timings_that_differ": different,
    }
    print(name, len(x), "identical rows excluding", sorted(skipped & set(x[0])))
result["rows"] = total
result["state"] = "pass"
if args.report:
    with args.report.open("x", encoding="utf8") as out:
        json.dump(result, out, indent=2)
print("PASS", total)
