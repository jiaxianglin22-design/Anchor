"""Check five endpoint streams against the NESO intervals and monthly durations."""

import calendar
import csv
import sys
from pathlib import Path

import numpy as np
import pandas as pd
from bundle import ROOT, grid_logs

out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "work" / "calendar.csv"
out.parent.mkdir(parents=True, exist_ok=True)
if not __debug__:
    raise RuntimeError("Assertions required")
if out.exists():
    raise FileExistsError(out)
rows = []
# National Energy System Operator, LFC 2024 Annual Report, p.13 Table 7.
# https://www.neso.energy/document/369421/download
ref = {
    "low": [28, 17, 37, 28, 21, 28, 13, 18, 31, 56, 43, 55, 375],
    "high": [8, 24, 21, 31, 10, 21, 10, 22, 12, 45, 37, 23, 262],
}
with grid_logs() as base:
    truth = pd.read_csv(base / "intervals.csv")
    sec = pd.read_csv(base / "seconds.csv")
    for side in ("low", "high"):
        # Reconstruct the complete endpoint stream of five query implementations.
        for method in ("Fast", "Patch", "Tier", "OFold", "V"):
            tape = pd.read_csv(base / f"{side}.{method}.csv")
            data = pd.read_csv(base / f"{side}.{method}.ordered", names=["request", "l", "r"])
            assert len(data) == tape.z.sum()
            for index, test in tape.iterrows():
                x = data[data.request == index][["l", "r"]].to_numpy()
                y = truth[(truth.side == side) & (truth.mHz == test.q)][["l", "r"]].to_numpy()
                assert test.z == len(x) and np.array_equal(x, y)
                if method in ("Fast", "Patch"):
                    assert test.probes <= 4 * test.z
                if test.q == 800:
                    assert len(x) == 0
        x = truth[(truth.side == side) & (truth.mHz == 200)]
        t = sec[(sec.side == side) & (sec.mHz == 200)]
        begin = 0
        all_seconds = 0
        for m in range(1, 13):
            end = begin + 86400 * calendar.monthrange(2024, m)[1]
            count = int(np.maximum(0, np.minimum(x.r + 1, end) - np.maximum(x.l, begin)).sum())
            mins = (count + 30) // 60
            assert (
                count == int(t.loc[t.month == m, "strict_s"].iloc[0]) and mins == ref[side][m - 1]
            )
            rows.append([side, m, count, mins, ref[side][m - 1]])
            all_seconds += count
            begin = end
        assert all_seconds == (x.r - x.l + 1).sum() and (all_seconds + 30) // 60 == ref[side][12]
        print(side, len(x), all_seconds, ref[side][12])
        rows.append([side, 0, all_seconds, (all_seconds + 30) // 60, ref[side][12]])
    with out.open("w", newline="", encoding="utf8") as f:
        w = csv.writer(f)
        w.writerow(["side", "month_0_annual", "seconds", "rounded_min", "official_min"])
        w.writerows(rows)
    print("PASS")
