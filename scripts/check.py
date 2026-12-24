"""Check archived measurements without loading the source columns.
Run with Python 3.11+, NumPy and pandas. No file in the release is changed.
"""

import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path
from statistics import median

import pandas as pd
from bundle import unpack

if not __debug__:
    raise RuntimeError("Python assertions are needed.")
HOME = Path(__file__).resolve().parent
ROOT = HOME.parent
RESULTS = ROOT / "results"

EXE = [sys.executable, "-B", "-X", "utf8"]


def sha(p):
    with p.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def release():
    manifest = ROOT / "SHA256SUMS"
    if manifest.exists():
        seen = set()
        for row in manifest.read_text(encoding="utf8").splitlines():
            h, path = row.split("  ", 1)
            p = (ROOT / path).resolve()
            assert p.is_relative_to(ROOT) and p.is_file() and path not in seen, path
            assert h == sha(p), path
            seen.add(path)
        print("Release checksums verified:", len(seen))


def rebuild():
    with tempfile.TemporaryDirectory() as t:
        work = Path(t)
        p = subprocess.run(
            [*EXE, str(HOME / "evidence.py"), str(RESULTS), str(work)],
            check=True,
            stdout=subprocess.PIPE,
            text=True,
            encoding="utf8",
        )
        assert p.stdout.strip().endswith("PASS")
        files = list(work.iterdir())
        assert len(files) == 21
        assert {f.name for f in files} == {
            f.name for f in TABLES.iterdir() if f.suffix in {".csv", ".tex"}
        }
        for f in files:
            expect = TABLES / f.name
            if f.suffix == ".tex":
                assert f.read_text(encoding="ascii") == expect.read_text(encoding="ascii"), f
            else:
                pd.testing.assert_frame_equal(
                    pd.read_csv(f), pd.read_csv(expect), check_dtype=False, rtol=1e-12, atol=1e-12
                )
        print("Rebuilt and matched 5 typeset tables and 16 numerical files.")
        repeat = derived / "repeat"
        report = work / "comparison.json"
        subprocess.run(
            [
                *EXE,
                str(HOME / "compare_repeat.py"),
                str(repeat),
                "--same-build",
                "--report",
                str(report),
            ],
            check=True,
        )
        second = json.loads(report.read_text(encoding="utf8"))
        assert second["rows"] == 31068
        for label, n, values in [
            ("original", 18, [26.1, 31.8, 32.3]),
            ("repeat", 17, [25.3, 29.0, 34.0]),
        ]:
            tests = second["paired_sweep_savings"][label]
            assert sum(a["rounds_faster"] for a in tests.values()) == n
            assert [
                round(tests[k]["median_percent_saved"], 1)
                for k in ["grid10", "wave10", "market10"]
            ] == values
        print("Matched both independent timing series in the gap sweep.")
        for code, log in [
            ("pieces_check.py", "pieces.csv"),
            ("summary_witness.py", "summary_witness.txt"),
        ]:
            s = subprocess.check_output([*EXE, str(HOME / code)], text=True, encoding="utf8")
            assert s.strip() == (RESULTS / log).read_text(encoding="utf-8-sig").strip()
        print("Passed block-summary, tight-bound, worked-example and multiple-cut checks.")


def csv(key):
    return pd.read_csv(RESULTS / (key + ".csv"))


def statements():
    x = csv("requests").merge(
        csv("cardinality"), on=["key", "n", "row", "k", "z"], validate="one_to_one"
    )
    y = csv("timings")
    col = pd.read_csv(ROOT / "data" / "columns.csv").set_index("key")
    keys = list(col.index)
    assert (
        len(keys) == 13
        and len(x) == 5296
        and int(x.f.sum()) == 6387818911
        and x.z.sum() == 1732112
    )
    assert list(x.key.unique()) == keys
    for key, g in x.groupby("key"):
        c = col.loc[key]
        assert g.n.eq(c.n).all() and len(g) == c.queries and g.z.sum() == c.intervals
        assert (g.k < 127).sum() == c.short_queries and g.loc[
            g.k < 127, "z"
        ].sum() == c.short_intervals
    for name, total, exceed, equal in [
        ("Fast", 2503246, 0, 8),
        ("Patch", 3297784, 0, 8),
        ("Tier", 2528488, 469, 76),
        ("OFold", 15512860, 3229, 46),
    ]:
        p = x[name + "_probes"]
        assert (
            p.sum() == total and (p > 4 * x.z).sum() == exceed and (p == 4 * x.z).sum() == equal
        )
    single = x.loc[x.z == 1]
    assert len(single) == 1992
    assert (single.Tier_probes > 4).sum() == 40 and (single.Tier_probes == 0).sum() == 474
    for name in ["Fast", "Patch"]:
        assert single[name + "_probes"].value_counts().to_dict() == {2: 1984, 4: 8}
    assert x.loc[
        (x.key == "water") & (x.k == 63) & (x.f == 30916), ["z", "Fast_probes", "Tier_probes"]
    ].values.tolist() == [[1, 2, 325]]
    grouped = x.groupby("key")[["Fast_probes", "Patch_probes", "OFold_probes"]].sum()
    assert (grouped.Fast_probes < grouped.OFold_probes).sum() == 12
    assert (grouped.Patch_probes < grouped.OFold_probes).all()

    def savings(q):
        return round(100 * (1 - q.Fast_probes.sum() / q.OFold_probes.sum()), 1)

    direct = x[x.OFold_scan == 0]
    assert (
        len(direct) == 5037
        and direct.Fast_probes.sum() == 745340
        and direct.OFold_probes.sum() == 6914773
    )
    assert savings(x) == 83.9 and savings(direct) == 89.2
    delta = x.OFold_probes - x.Fast_probes
    assert round(100 * delta[x.OFold_scan == 1].sum() / delta.sum(), 1) == 52.6
    short = x[x.k < 127]
    assert (
        len(short) == 318 and (short.Patch_relFast < 1).sum() == 308 and short.z.sum() == 1267974
    )
    assert x.loc[x.switched == 1, "z"].sum() == 677068

    def pair(campaign, col, a, b):
        w = y.loc[y.campaign == campaign].pivot(
            index=["key", "round"], columns="method", values=col
        )
        return (w[a] / w[b]).unstack().loc[keys]

    for camp, field, a, b, num in [
        ("R8", "setup", "Fast", "Anchor", 13),
        ("R9", "short", "Patch", "Fast", 13),
        ("R9", "query", "Patch", "V", 11),
        ("R9", "query", "Patch", "OT", 9),
        ("R9", "query", "Patch", "OFold", 4),
        ("R9", "query", "Fast", "OFold", 2),
        ("R9", "total", "Tier", "OFold", 13),
        ("R9", "total", "OFold", "Patch", 13),
    ]:
        assert (pair(camp, field, a, b).median(axis=1) < 1).sum() == num
    assert (pair("R8", "total", "Fast", "Anchor") < 1).sum().sum() == 38
    for a in ["Fast", "Patch"]:
        g = pair("R9", "query", a, "Tier").median(axis=1)
        assert g[g < 1].index.tolist() == ["market100"]
    g = pair("R9", "short", "Patch", "Fast").median(axis=1)
    assert [round(100 * (1 - median(z)), 1) for z in (g.iloc[:9], g.iloc[9:])] == [28.7, 25.3]
    proof = csv("proof")
    m = proof[proof.method.isin(["Fast", "Patch"])]
    assert (
        (m.z == 2).all() and (m.probes == 8).all() and m.groupby(["scale", "id"]).ngroups == 315
    )
    r, u, f = [csv(s) for s in ["real", "runs", "frames"]]
    assert len(r) == 4212 and len(u) == 3744 and len(f) == 11232
    h = r[
        (r.key == "wave10") & (r.q == 900) & (r["round"] == 0) & (r.method == "Fast")
    ].set_index("k")
    assert (
        h.f.eq(9000000).all()
        and h.loc[[1, 256, 512], "z"].tolist() == [75684, 16, 1]
        and h.loc[256, "probes"] == 50
    )
    assert h.loc[[1, 256, 512], "probes"].tolist() == [27424, 50, 2]
    w = (
        r[(r.key == "wave10") & (r.method == "Fast")]
        .groupby(["k", "round"])[["ns", "z"]]
        .sum()
        .groupby("k")
        .median()
    )
    assert w.loc[[256, 512], "z"].tolist() == [20264, 3948]
    assert w.loc[[256, 512], "ns"].div(1e6).round(2).tolist() == [11.87, 2.02]
    trade = r[(r.key == "market10") & (r["round"] == 0) & (r.k == 4096) & (r.method == "Patch")]
    assert trade[["f", "z", "probes"]].sum().tolist() == [15000737, 65, 130]
    scale = ["grid10", "wave10", "market10"]
    times = r.groupby(["key", "round", "method"]).ns.sum().unstack()
    assert (times.Patch < times.Fast).sum() == 18
    assert (100 * (1 - times.Patch.div(times.Fast).groupby("key").median())).reindex(scale).round(
        1
    ).tolist() == [26.1, 31.8, 32.3]
    b = u.groupby(["key", "k", "round", "method"]).ns.sum().unstack()
    ratio = (b.Runs / b.Fast).groupby(["key", "k"]).median().unstack()
    assert ratio.loc[scale, 4096].round(2).tolist() == [2.54, 45.27, 2.29]
    assert ratio.loc[:, ratio.columns <= 256].lt(1).all().all()
    sums = u[(u.key == "wave10") & (u.method == "Runs") & (u["round"] == 0) & (u.k == 4096)][
        ["runs", "z"]
    ].sum()
    assert sums.tolist() == [334468, 291]
    dec = f[f.method == "Fast"]
    assert (dec.decodes / dec.z).max() == 3.125
    v = f.groupby(["key", "frame", "round", "method"]).ns.sum().unstack()
    comp = (v.Patch / v.OFold).groupby(["key", "frame"]).median().unstack()
    assert comp.loc[scale, 64].round(2).tolist() == [0.21, 0.87, 0.32]
    assert comp.loc[scale, 512].round(2).tolist() == [0.98, 1.11, 1.35]
    c = csv("calendar")
    assert len(c) == 26 and (c.rounded_min == c.official_min).all()
    annual = c[c.month_0_annual == 0].set_index("side")
    assert annual.loc[["low", "high"], "seconds"].tolist() == [22529, 15708]
    assert annual.loc[["low", "high"], "rounded_min"].tolist() == [375, 262]
    upper = csv("upper").set_index("metric")["count"]
    assert (upper.queries, upper["empty"], upper.multi_cut_query) == (885744, 309736, 6931)
    assert (RESULTS / "lower.txt").read_text(encoding="utf8").strip().endswith("PASS")
    print("Verified headline counts, ratios, bounds, timing scopes and all 24 monthly durations.")


if __name__ == "__main__":
    release()
    statements()
    with tempfile.TemporaryDirectory() as folder:
        derived = Path(folder)
        unpack("derived", derived)
        unpack("repeat", derived / "repeat")
        TABLES = derived / "tables"
        rebuild()
        subprocess.run([*EXE, str(HOME / "check_visuals.py"), str(derived)], check=True)
        subprocess.run(
            [*EXE, str(HOME / "calendar_check.py"), str(derived / "calendar.csv")], check=True
        )
        pd.testing.assert_frame_equal(pd.read_csv(derived / "calendar.csv"), csv("calendar"))
        subprocess.run([*EXE, str(HOME / "framework.py")], check=True)
        subprocess.run(
            [*EXE, str(HOME / "verify.py"), "--logs-only", "--out", str(derived / "logs")],
            check=True,
        )
    print("PASS")
