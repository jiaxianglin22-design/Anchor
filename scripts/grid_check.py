"""Regenerate the event trace and gap sweep for the case study from the archived year.
python grid_check.py WORK_DIR GRID_EXE NEW_OUTPUT_DIR
"""

import argparse
import hashlib
import io
import subprocess
from pathlib import Path

import numpy as np
import pandas as pd
from bundle import grid_logs

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument("work", type=Path)
ap.add_argument("executable", type=Path)
ap.add_argument("out", type=Path)
a = ap.parse_args()
if not __debug__:
    raise RuntimeError("Run with assertions enabled.")
raw = a.work / "year.f8"
with raw.open("rb") as f:
    assert (
        hashlib.file_digest(f, "sha256").hexdigest()
        == "708771cc2c5f060611c31a76b1c8288f466938114fb7571790c89f569e4a1722"
    )
v = np.memmap(raw, "<f8", "r")
assert len(v) == 366 * 86400
a.out.mkdir(parents=True, exist_ok=False)
q = subprocess.run(
    [str(a.executable.resolve()), str(raw.resolve())], stdout=subprocess.PIPE, check=True
)
res = pd.read_csv(io.BytesIO(q.stdout), dtype={"endpoint_digest": "string"})
assert res.shape == (52, 8) and res.groupby(["side", "k", "method"]).size().eq(1).all()
assert set(res.method) == {"Fast", "Patch"}
with grid_logs() as ref:
    seen = pd.read_csv(ref / "intervals.csv")
    for side in ["low", "high"]:
        h = np.flatnonzero(v < 49.8 if side == "low" else v > 50.2)
        d = np.diff(h)
        if side == "low":
            i = np.nonzero(d == 2)[0][0]
            p = int(h[i])
            loc = np.arange(p - 4, p + 21)
            assert p == 1231741 and v[p + 1] == 49.8
            trace = pd.DataFrame(
                {
                    "position": loc,
                    "relative_s": loc - p,
                    "frequency_hz": v[loc],
                    "below": (v[loc] < 49.8).astype(int),
                }
            )
            trace.to_csv(a.out / "grid-trace.csv", index=False, float_format="%.3f")
        for k in (2**i for i in range(13)):
            cuts = np.flatnonzero(d > k)
            l, r = h[np.r_[0, cuts + 1]], h[np.r_[cuts, len(h) - 1]]
            rows = res[(res.side == side) & (res.k == k)]
            assert len(rows) == 2 and rows.hits.eq(len(h)).all() and rows.z.eq(len(l)).all()
            assert (
                rows.span_seconds.eq(sum(r - l + 1)).all()
                and rows.probes.between(0, 4 * len(l)).all()
            )
            assert rows.endpoint_digest.nunique() == 1
            if k == 1:
                t = seen.loc[(seen.side == side) & (seen.mHz == 200), ["l", "r"]].to_numpy()
                assert np.array_equal(np.c_[l, r], t)
                for _, row in rows.iterrows():
                    old = pd.read_csv(ref / f"{side}.{row.method}.csv", dtype={"hash": "string"})
                    src = old.loc[old.q.eq(200)].iloc[0]
                    assert row.endpoint_digest == src["hash"] and row.probes == src.probes
        print(side, "strict hits", len(h), "one-second interruptions", sum(d == 2))
    res.to_csv(a.out / "grid-sweep.csv", index=False)
    print("PASS: each SQLite answer equals the direct scan. Counts and spans also match NumPy.")
