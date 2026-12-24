"""Independent checks for chart data, break-even projections and the year sweep.

    Called by scripts/check.py on the tables and chart data from derived.zip.

Reads tabular observations only. Does not call the plotting or table scripts.
"""

import sys
from pathlib import Path

import numpy as np
import pandas as pd

if not __debug__:
    raise RuntimeError("Enable assertions for this check.")
home = Path(__file__).resolve().parent

r = home.parent / "results"
t = Path(sys.argv[1]) / "tables"
a = Path(sys.argv[1]) / "charts"


def log(name):
    return pd.read_csv(r / f"{name}.csv")


def same(name, ref, keys):
    observed = pd.read_csv(a / f"{name}.csv")

    def ordered(df):
        assert not df.duplicated(keys).any() and not df.isna().any().any(), name
        return df.sort_values(keys).reset_index(drop=True)

    pd.testing.assert_frame_equal(
        ordered(observed),
        ordered(ref[observed.columns]),
        check_dtype=False,
        check_names=False,
        rtol=1e-11,
        atol=1e-11,
        obj=name,
    )


def summarize(values, index, fields):
    # Explicit per-group quantiles in the standard linear convention.
    output = []
    for group, g in values.groupby(index):
        for q in [0.25, 0.50, 0.75]:
            row = {**dict(zip(index, group)), "quantile": q}
            for col in fields:
                row[col] = np.quantile(g[col].to_numpy(), q, method="linear")
            output.append(row)
    return pd.DataFrame(output)


def charts():
    x, h, u, p = (log(s) for s in ["requests", "real", "runs", "proof"])
    raw = h[(h.method == "Fast") & (h["round"] == 0)]
    same("fixed-hits", raw[(raw.key == "wave10") & (raw.q == 900)], ["k"])
    # One unique coordinate per method, retaining multiplicity and zero probes.
    methods = ["Fast", "Patch", "Tier", "OFold"]
    rows = []
    for method in methods:
        pos = x.groupby(["z", method + "_probes"]).size()
        assert pos.sum() == 5296 and pos.index.get_level_values(0).min() >= 1
        rows += [(method, z, b, wt) for (z, b), wt in pos.items()]
    same(
        "probe-tail",
        pd.DataFrame(rows, columns=["method", "sessions", "probes", "queries"]),
        ["method", "sessions", "probes"],
    )
    witness = log("witness")
    e = witness[witness.method.isin(methods)].pivot(
        index="blocks", columns="method", values="reads"
    )
    f = p.groupby(["n", "method"]).probes.median().unstack()
    ref = pd.concat(
        [e[methods], f[methods]], keys=["blocks", "positions"], names=["unit", "size"]
    )
    same("fixed-output-probes", ref.reset_index(), ["unit", "size"])
    assert p[p.method.eq("OFold")].groupby("n").fallback.mean().tolist() == [0, 1, 1, 1, 1]
    six = methods + ["V", "OT"]
    v = p.pivot_table(index=["n", "round"], columns="method", values="ns", aggfunc="sum") / 1e3
    v = v.reset_index().rename(columns={"n": "positions"})
    same("fixed-output-us", summarize(v, ["positions"], six), ["positions", "quantile"])
    shift = ["key", "k"]
    w = u.pivot_table(index=shift + ["round"], columns="method", values="ns", aggfunc="sum")
    w["Runs/Fast"] = w.Runs / w.Fast
    same("run-merge", summarize(w.reset_index(), shift, ["Runs/Fast"]), shift + ["quantile"])
    rows = []
    tm = log("timings")
    ab = log("ablate")
    for title, items, by, unit, category, top, base in [
        ("Setup", tm[tm.campaign.eq("R8")], "round", "setup", "method", "Fast", "Anchor"),
        ("Batch", tm[tm.campaign.eq("R8")], "round", "total", "method", "Fast", "Anchor"),
        ("k < 127", tm[tm.campaign.eq("R9")], "round", "short", "method", "Patch", "Fast"),
        ("All gaps", tm[tm.campaign.eq("R9")], "round", "query", "method", "Patch", "Fast"),
        *[
            (name, ab[ab.band.eq(0)], "run", "cpu", "mode", i, 0)
            for i, name in enumerate(["Mask", "+ Skip", "+ Scan"], 1)
        ],
    ]:
        for key, obs in items.groupby("key"):
            y = obs.pivot(index=by, columns=category, values=unit)
            val = (y[top] / y[base]).to_numpy()
            q1, med, q3 = np.quantile(val, [0.25, 0.5, 0.75])
            rows.append((title, key, len(y), q1, med, q3))
    pairs = pd.DataFrame(rows, columns=["metric", "key", "rounds", "q1", "median", "q3"])
    assert len(pairs) == 91 and pairs.q1.min() >= 0.20 and pairs.q3.max() <= 2.5
    assert pairs["median"].min() >= 0.2 and pairs["median"].max() <= 1.2
    assert pairs.loc[pairs["median"] > 1, ["metric", "key"]].values.tolist() == [
        ["All gaps", "freq"]
    ]
    same("paired", pairs, ["metric", "key"])
    same(
        "gap-sweep-output", raw.groupby(shift, as_index=False)[["f", "z", "probes"]].sum(), shift
    )
    times = (
        h.pivot_table(index=shift + ["round"], columns="method", values="ns", aggfunc="sum") / 1e6
    )
    same("gap-sweep-ms", summarize(times.reset_index(), shift, six), shift + ["quantile"])
    assert len(list(a.glob("*.csv"))) == 8
    print(
        "Matched all 8 chart-data exports, 91 paired cells and 4 complete sets of 5,296 query weights."
    )


def grid():
    s = pd.read_csv(r / "grid-sweep.csv", dtype={"endpoint_digest": "string"})
    assert len(s) == 52 and not s.duplicated(["side", "k", "method"]).any()
    assert s.groupby(["side", "k"])["endpoint_digest"].nunique().eq(1).all()
    for side, hits, z1, z2 in [("low", 22529, 1205, 1031), ("high", 15708, 988, 766)]:
        for alg in ["Fast", "Patch"]:
            q = s[s.side.eq(side) & s.method.eq(alg)].sort_values("k")
            assert list(q.k) == [2**j for j in range(13)]
            assert q.hits.eq(hits).all() and q.z.is_monotonic_decreasing
            assert q.z.tolist()[:2] == [z1, z2] and q.span_seconds.is_monotonic_increasing
            assert q.span_seconds.tolist()[:2] == [hits, hits + z1 - z2]
            assert q.probes.between(0, 4 * q.z).all()
    tr = log("grid-trace")
    assert tr.relative_s.tolist() == list(range(-4, 21))
    assert (tr.relative_s + 1231741 == tr.position).all()
    assert (tr.frequency_hz.lt(49.8) == tr.below).all()
    assert tr.set_index("relative_s").loc[[0, 1, 2], "frequency_hz"].tolist() == [
        49.798,
        49.8,
        49.799,
    ]
    h = tr.loc[tr.below.eq(1), "relative_s"].values
    for k, want in [(1, [(0, 0), (2, 16)]), (2, [(0, 16)])]:
        parts = np.split(h, np.where(np.diff(h) > k)[0] + 1)
        assert [(a[0], a[-1]) for a in parts] == want
    print("Verified the 25-point event trace and 52 annual sweep records.")


def reuse():
    y = log("timings")
    meas = y[y.campaign.eq("R9") & y.key.eq("market100")].set_index(["round", "method"])
    calc = pd.read_csv(t / "reuse.csv")
    assert len(calc) == 30 and not calc.duplicated(["round", "baseline"]).any()
    for rec in calc.itertuples(index=False):
        p = meas.loc[rec.round, "Patch"]
        b = meas.loc[rec.round, rec.baseline]
        assert rec.extra_setup_ns == p.setup - b.setup
        assert rec.saved_per_pass_ns == b["query"] - p["query"]
        # Integer comparison at every pass through all breakpoints.
        P = np.arange(1, 12001, dtype="int64")
        obs = p.setup + P * p["query"] < b.setup + P * b["query"]
        implied = (P >= rec.first_better_pass) & (
            pd.isna(rec.last_better_pass) | (P <= rec.last_better_pass)
        )
        assert np.array_equal(obs, implied)

    def first(m):
        return sorted(calc.loc[calc.baseline.eq(m), "first_better_pass"].dropna().astype(int))

    assert first("V") == [3, 4, 4, 4, 4, 5] and first("OT") == [4, 5, 6, 7, 8, 9]
    assert first("Tier") == [383, 479, 843, 1028, 1720]
    print("Verified the cost projection for 6 rounds and 5 alternatives on Trade100.")


if __name__ == "__main__":
    charts()
    grid()
    reuse()
    print("PASS")
