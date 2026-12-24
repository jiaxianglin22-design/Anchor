"""Rebuild every numerical table and all campaign summaries from the checked logs.
Run scripts/evidence.py [RESULTS_DIR DERIVED_DIR].
"""

import sys
from pathlib import Path

import numpy as np
import pandas as pd

HERE = Path(__file__).resolve().parent
LOG = HERE.parent / "results"
TAB = HERE.parent / "work" / "tables"
if __name__ == "__main__" and len(sys.argv) != 1:
    if len(sys.argv) != 3:
        raise SystemExit("Supply both input and output paths.")
    LOG = Path(sys.argv[1])
    TAB = Path(sys.argv[2])


def csv(name):
    return pd.read_csv(LOG / (name + ".csv"))


X = csv("requests").merge(
    csv("cardinality"), on=["key", "row", "n", "k", "z"], validate="one_to_one"
)
Y = csv("timings")
A = csv("ablate")
D, H, R, S = map(csv, ["space", "proof", "real", "sql"])
U = csv("runs")
F = csv("frames")
K = list(X.key.unique())
labels = dict(
    zip(
        K,
        [
            "Air",
            "River",
            "Power",
            "Wrist",
            "Home",
            "GB",
            "Gas",
            "Appl.",
            "Jena",
            "Grid",
            "H1",
            "Trade",
            "Trade100",
        ],
    )
)
citations = dict(
    zip(
        K,
        [
            "air",
            "usgs",
            "power",
            "pam",
            "home",
            "neso",
            "gas",
            "appl",
            "jena",
            "neso",
            "gwdata",
            "trades",
            "trades",
        ],
    )
)
names = ["V", "OT", "Tier", "OFold", "Fast", "Patch"]
measured = ["Tier", "OFold", "Fast", "Patch"]
display = ["Fast", "Patch", "Tier", "OFold"]
Z = Y.query('campaign=="R9"')
M = X.groupby("key").sum(numeric_only=True).reindex(K)
M["n"] = X.groupby("key").n.first()
M["Q"] = X.groupby("key").size()


def paired(campaign, field, top, bottom):
    v = Y.loc[Y.campaign.eq(campaign)].pivot(
        index=["key", "round"], columns="method", values=field
    )
    return (v[top] / v[bottom]).unstack().reindex(K)


def ablate(mode, field="cpu"):
    v = A.loc[A.band.eq(0)].pivot(index=["key", "run"], columns="mode", values=field)
    return (v[mode] / v[0]).unstack().reindex(K)


def passage(frame, by):
    return frame.groupby([*by, "round", "method"]).ns.sum().unstack()


def compression(f, ref):
    # Same queries, answers and logical source visits as in the raw gap sweep.
    by = ["key", "method", "id"]
    cols = ["q", "k", "threshold", "f", "z", "hash", "probes"]
    reference = ref.loc[ref.method.isin(display)].groupby(by)[cols].first()
    assert len(f) == 3 * 8 * 4 * 117 and set(f.frame) == {0, 64, 512}
    assert f.groupby(by)[cols].nunique().eq(1).all().all()
    assert f.groupby(by)[cols].first().equals(reference)
    assert f.groupby(["key", "frame", "method", "round", "id"]).size().eq(1).all()
    assert f.groupby(["key", "frame", "method", "id", "order"]).size().eq(2).all()
    assert (
        f.groupby(by + ["frame"])[["decodes", "zbytes", "stored_bytes"]]
        .nunique()
        .eq(1)
        .all()
        .all()
    )
    assert f.decodes.between(0, f.probes).all() and f.ns.gt(0).all()
    assert (f[f.frame == 0].decodes == 0).all()
    assert (f[f.frame == 0].stored_bytes == 80000000).all()
    assert ((f.decodes == 0) == (f.zbytes == 0)).all()
    assert f.groupby(["key", "frame"]).stored_bytes.nunique().eq(1).all()
    for key, rows in f.groupby(["key", "frame"]):
        orders = rows.loc[rows.id == 0].pivot(index="round", columns="order", values="method")
        from collections import Counter

        cnt = Counter(pair for row in orders.values for pair in zip(row, row[1:]))
        assert len(cnt) == 12 and all(x == 2 for x in cnt.values())
    r = f.loc[f.frame.ne(0)].copy()
    assert (r.loc[r.probes.ne(0), "decodes"] > 0).all()
    assert (
        r.loc[r.method.isin(["Fast", "Patch"]), "decodes"]
        <= 4 * r.loc[r.method.isin(["Fast", "Patch"]), "z"]
    ).all()
    assert (r.z > 0).all()


def frame_tables():
    by = ["frame", "key", "method"]
    f = F.assign(per_interval=F.decodes / F.z)
    runs = f.groupby(by + ["round"]).agg(
        time_ms=("ns", "sum"),
        hits=("f", "sum"),
        intervals=("z", "sum"),
        visits=("probes", "sum"),
        decodes=("decodes", "sum"),
        decoded_frame_bytes=("zbytes", "sum"),
        max_per_interval=("per_interval", "max"),
        stored_bytes=("stored_bytes", "first"),
        calls=("id", "size"),
    )
    runs["time_ms"] /= 1e6
    runs.to_csv(TAB / "frame-passes.csv")
    m = runs.groupby(level=by).median()
    assert (m.calls == 39).all()
    m.to_csv(TAB / "frame-medians.csv")
    print("Retrieval (ms) by uncompressed frame size (values)")
    print(m.time_ms.unstack().round(3))
    print("Decode counts")
    print(m.decodes.unstack().round().astype(int))
    print("Maximum decode count divided by number of returned intervals")
    print(m.max_per_interval.unstack().round(3))
    print("Paired time ratios and median per column")
    p = runs.time_ms.unstack("method")
    for method in ("Tier", "OFold"):
        for num in ("Fast", "Patch"):
            p[num + "_to_" + method] = p[num] / p[method]
    p.to_csv(TAB / "frame-ratios.csv")
    print(p.iloc[:, 4:].groupby(level=[0, 1]).median().round(5))


def validate():
    if not __debug__:
        raise RuntimeError("Run with assertions enabled.")
    assert (len(K), len(X), X.z.sum()) == (13, 5296, 1732112)
    assert M.Q.tolist() == [560] * 9 + [64] * 4
    assert (X.z <= X.f).all() and (X.f <= X.n).all()
    assert (X.groupby("key").n.nunique() == 1).all()
    for m in measured:
        assert M[m + "_probes"].eq(Z.query("method==@m").groupby("key").probes.first()).all()
    for m in ("Fast", "Patch"):
        assert X[m + "_probes"].between(0, 4 * X.z).all()
    assert X[X.k < 127].z.sum() == 1267974 and X.switched.sum() == 60
    assert not X.loc[X.k >= 127, "switched"].any()
    assert X.loc[X.k >= 127, "Patch_probes"].equals(X.loc[X.k >= 127, "Fast_probes"])
    assert (
        len(A) == 13 * 2 * 8 * 4 and A.groupby(["key", "band", "run"]).token.nunique().eq(1).all()
    )
    assert A.groupby(["key", "band", "mode", "pos"]).size().eq(2).all()
    assert all(
        A.loc[(A.band == 0) & (A["mode"] == m)]
        .groupby("key")
        .probes.first()
        .eq(X.loc[X.k < 127].groupby("key")[label + "_probes"].sum())
        .all()
        for m, label in ((0, "Fast"), (3, "Patch"))
    )
    assert H.z.eq(2).all() and H.loc[H.method.isin(["Patch", "Fast"]), "probes"].eq(8).all()
    for data, r, m, count in (
        (D, 1, 2, 54),
        (S, 4, 4, 27),
        (H, 6, 6, 315),
        (R, 6, 6, 117),
        (U, 8, 4, 117),
    ):
        q = data.groupby(["n", "key", "id"])
        assert len(q) == count and len(data) == r * m * count
        assert (q[["f", "z", "k", "threshold", "hash"]].nunique() == 1).all().all()
        assert (data.groupby(["n", "key", "method", "id"]).probes.nunique() == 1).all()
        assert data.groupby(["n", "key", "method", "round", "id"]).size().eq(1).all()
        if r >= m:
            assert data.groupby(["n", "key", "method", "id"]).order.nunique().eq(m).all()
            assert data.groupby(["n", "key", "method", "id", "order"]).size().eq(r // m).all()
        for i in ("Fast", "Patch"):
            z = data.loc[data.method == i]
            assert z.probes.between(0, 4 * z.z).all()
    assert R.groupby(["key", "q"]).f.nunique().eq(1).all()
    assert (
        R.groupby(["key", "q", "k"])
        .z.first()
        .groupby(level=[0, 1])
        .apply(lambda s: s.is_monotonic_decreasing)
        .all()
    )
    assert np.all(Y.setup + Y["query"] == Y.total)
    cols = ["k", "q", "threshold", "f", "z", "hash"]
    assert U.groupby(["key", "id"])[cols].first().equals(R.groupby(["key", "id"])[cols].first())
    assert U.groupby(["key", "q"])["runs"].nunique().eq(1).all()
    assert (U[U.k == 1].runs == U[U.k == 1].z).all()
    assert U[U.method == "Runs"].probes.eq(0).all()
    assert len(U) == 3744
    compression(F, R)
    assert (X.OFold_scan.eq(1) == (X.OFold_work.lt(0))).all()
    assert X.OFold_scan.sum() == 259
    assert (
        X.OFold_scan.eq(1) == (X.k.lt(256) & (3 * X.OFold_work.abs() >= np.ceil(X.n / 1024)))
    ).all()
    assert X.z.min() > 0
    assert tuple(
        csv("pieces").set_index("metric")["count"].loc[["any_middle", "uncertain", "certain"]]
    ) == (7057, 6931, 126)


def report():
    print("Actual OFold path, one workload pass")
    v = X.groupby("OFold_scan").agg(
        requests=("k", "size"), Fast=("Fast_probes", "sum"), OFold=("OFold_probes", "sum")
    )
    v["reduction"] = 1 - v.Fast / v.OFold
    v["difference_share"] = (v.OFold - v.Fast) / (v.OFold - v.Fast).sum()
    print(v)
    v.to_csv(TAB / "ofold-routes.csv")
    for method in display:
        p = X[method + "_probes"]
        print(method, ">4z", sum(p > 4 * X.z), "=4z", sum(p == 4 * X.z), "maximum", max(p / X.z))
    agg = M[["z"] + [m + "_probes" for m in display]].copy()
    for m in display:
        agg[m + "_pooled"] = agg[m + "_probes"] / agg.z
        agg[m + "_max"] = (X[m + "_probes"] / X.z).groupby(X.key).max()
    agg.to_csv(TAB / "probes.csv")
    print("Same-size payload bits per position")
    bp = R.groupby(["key", "method"]).vector_bytes.first().unstack()[display] * 8 / 1e7
    bp["Runs"] = U[U.method == "Runs"].groupby("key").vector_bytes.first() * 8 / 1e7
    assert np.allclose(
        U.groupby(["key", "method"])
        .vector_bytes.first()
        .unstack()
        .sort_index()[["Fast", "Patch", "Tier"]]
        * 8
        / 1e7,
        bp[["Fast", "Patch", "Tier"]],
    )
    print(bp.round(4))
    bp.to_csv(TAB / "payload.csv")
    print("Separate four-way comparison with Runs")
    v = passage(U, ["key", "k"])
    v["Runs_over_Fast"] = v.Runs / v.Fast
    v.to_csv(TAB / "runs-by-gap-ns.csv")
    print(v.Runs_over_Fast.groupby(["key", "k"]).median().unstack(0).round(5))
    for g, q in [("small", U[U.k < 127]), ("other", U[U.k >= 127]), ("all", U)]:
        t = passage(q, ["key"])
        print(g, t.groupby(level=0).median().div(1e6).round(5))
        t["Runs_over_Fast"] = t.Runs / t.Fast
        t.to_csv(TAB / ("runs-" + g + "-ns.csv"))
    print("Calls at k=4096")
    print(U.query("method=='Runs' and k==4096 and round==0").groupby("key")[["runs", "z"]].sum())
    data = {}
    for name, grid in (
        ("Fast/Anchor setup", paired("R8", "setup", "Fast", "Anchor")),
        ("Fast/Anchor total", paired("R8", "total", "Fast", "Anchor")),
        ("Patch/Fast short", paired("R9", "short", "Patch", "Fast")),
        ("Patch/Fast all", paired("R9", "query", "Patch", "Fast")),
        ("Mask/base cpu", ablate(1)),
        ("Skip/base cpu", ablate(2)),
        ("Patch/base cpu", ablate(3)),
        ("Patch/base wall", ablate(3, "wall")),
    ):
        data[name] = grid.median(axis=1)
    ratio = pd.DataFrame(data)
    print("Medians of round-paired ratios per column")
    print(ratio.round(4).to_string())
    print(
        pd.DataFrame(
            {
                "regular": ratio.iloc[:9].median(),
                "scale": ratio.iloc[9:].median(),
                "improved": (ratio < 1).sum(),
            }
        ).round(6)
    )
    ratio.to_csv(TAB / "paired.csv")
    print(
        "Queries and intervals in short path",
        len(X[X.k < 127]),
        X[X.k < 127].z.sum(),
        X[X.k < 127].z.sum() / X.z.sum(),
    )
    print(
        "Pointwise wins, median of per-round ratios",
        (X.loc[X.k < 127, "Patch_relFast"] < 1).sum(),
    )
    print("Probes", M[[m + "_probes" for m in measured]].sum().to_dict())
    print("Comparison against OFold")
    for m in ("Tier", "Fast", "Patch"):
        print(
            m,
            (M[m + "_probes"] < M.OFold_probes).sum(),
            1 - M[m + "_probes"].sum() / M.OFold_probes.sum(),
        )
    print("Query visits for Fast at cap", (X.Fast_probes == 4 * X.z).sum())
    print("Boundary pairs", X.switched.sum(), X.loc[X.switched == 1, "z"].sum())
    print("Input counts", X.f.sum(), sum(M.n))
    print("Window and position timings on 2^20")
    print(passage(S, ["key"]).groupby(level=0).median() / 1e6)
    GP = passage(R, ["key"])
    print("10M pass medians (ms)")
    print(GP.groupby(level=0).median() / 1e6)
    for method in ["Fast", "OFold", "Tier", "V", "OT"]:
        print(
            "10M Patch/" + method,
            (GP.Patch / GP[method]).groupby(level=0).median().round(5).to_dict(),
            "round wins",
            int((GP.Patch < GP[method]).sum()),
        )
    print("Payload ratios")
    a = pd.concat([D, S])
    a = a.groupby(["n", "key", "method"]).vector_bytes.first().unstack()
    print((a.Ray / a.Fast).round(5))
    print("Two-interval medians in us", passage(H, ["n"]).groupby(level=0).median().div(1000))
    print("Relative complete batch and query")
    for num, den in [
        ("Fast", "Tier"),
        ("Fast", "OFold"),
        ("Patch", "V"),
        ("Patch", "OT"),
        ("Patch", "Tier"),
        ("Patch", "OFold"),
        ("Tier", "OFold"),
        ("OFold", "Patch"),
    ]:
        for kind in ("query", "total"):
            r = paired("R9", kind, num, den).median(axis=1)
            print(
                num,
                den,
                kind,
                "medians",
                round(r[:9].median(), 5),
                round(r[9:].median(), 5),
                "wins",
                sum(r < 1),
            )


def tables():
    def emit(name, lines):
        (TAB / (name + ".tex")).write_text(
            "% Generated by evidence.py from results\n" + "\n".join(lines) + "\n",
            encoding="ascii",
        )

    def line(*fields):
        return " & ".join(str(w) for w in fields) + r" \\"

    def highlight(val, text, members, kind):
        low = min(members)
        if val != low:
            return text
        if kind == "time":
            macro = "timewin"
        else:
            macro = "costtie" if sum(x == low for x in members) > 1 else "costwin"
        return "\\" + macro + "{" + text + "}"

    def best(series, names, kind="time", dec=2):
        vals = series[names]
        return [highlight(v, f"{v:.{dec}f}", vals, kind) for v in vals]

    tq = Z.groupby(["key", "method"])["query"].median().unstack() / 1e6
    main = []
    for j, key in enumerate(K):
        if j == 9:
            main.append(r"\midrule")
        data = M.loc[key]
        g = X[X.key == key]
        b = pd.Series({m: (g[m + "_probes"] / g.z).max() for m in display})
        main.append(
            line(
                labels[key] + r"~\cite{" + citations[key] + "}",
                f"{data.n:,.0f}",
                f"{data.f / data.Q:,.0f}",
                f"{data.z:,.0f}",
                *best(b, display, "cost"),
                *best(tq.loc[key], display + ["OT", "V"]),
            )
        )
    emit("primary", main)
    p = passage(S, ["key"]).groupby(level=0).median() / 1e6
    size = S.groupby(["key", "method"]).vector_bytes.first().unstack() / 2**20
    rows = []
    for k in K[9:12]:
        r = size.loc[k]
        rows.append(
            line(
                labels[k],
                *best(r, ["Ray", "Fast"], "cost"),
                f"{r.Ray / r.Fast:.2f}",
                *[
                    highlight(
                        p.loc[k, i],
                        format(p.loc[k, i], ",.0f" if i == "Window" else ".2f"),
                        p.loc[k],
                        "time",
                    )
                    for i in ("Window", "V", "Ray", "Fast")
                ],
            )
        )
    emit("position", rows)
    gp = passage(R, ["key"]).groupby(level=0).median() / 1e6
    emit("sweep", [line(labels[key], *best(gp.loc[key], names)) for key in K[9:12]])
    v = (
        Z[Z.key == "market100"]
        .groupby("method")[["setup", "query", "total", "peak_KiB"]]
        .median()
    )
    z = v.div([1e6, 1e6, 1e6, 1024], axis=1)
    batch = []
    for m in names:
        a = paired("R9", "total", m, "Fast").median(axis=1)
        z.loc[m, "Regular"] = a[:9].median()
        z.loc[m, "Scale"] = a[9:].median()
    for m in names:
        vals = [
            highlight(z.loc[m, i], f"{z.loc[m, i]:,.2f}", z[i], "time")
            for i in ["Regular", "Scale", "setup", "query", "total"]
        ]
        batch.append(
            line(
                m,
                *vals,
                highlight(
                    z.loc[m, "peak_KiB"], f"{z.loc[m, 'peak_KiB']:,.0f}", z["peak_KiB"], "cost"
                ),
            )
        )
    emit("batch", batch)
    # Maximum over individual requests. The unit is decoder calls / intervals.
    c = F.loc[F.frame.ne(0)].copy()
    c["ratio"] = c.decodes / c.z
    mi = c.groupby(["frame", "key", "method"]).ratio.max().unstack()
    vals = [best(mi.loc[(frame, k)], display, "cost", 3) for frame in (64, 512) for k in K[9:12]]
    emit("decodes", [line(m, *row) for m, row in zip(display, zip(*vals))])
    # Intervals of strict improvement for integer r >= 1, with S, Q fixed
    # within the same R9 round. Empty upper limit = no finite upper bound.
    proj = []
    for run, grp in Z.loc[Z.key.eq("market100")].groupby("round"):
        v = grp.set_index("method")
        for m in names:
            if m == "Patch":
                continue
            extra = int(v.at["Patch", "setup"] - v.at[m, "setup"])
            saving = int(v.at[m, "query"] - v.at["Patch", "query"])
            if saving > 0:
                lo, hi = max(1, extra // saving + 1), None
            elif saving == 0:
                lo, hi = (1, None) if extra < 0 else (None, None)
            else:
                hi = (-extra - 1) // (-saving)
                lo, hi = (1, hi) if hi >= 1 else (None, None)
            proj.append((run, m, extra, saving, lo, hi))
    frame = pd.DataFrame(
        proj,
        columns=[
            "round",
            "baseline",
            "extra_setup_ns",
            "saved_per_pass_ns",
            "first_better_pass",
            "last_better_pass",
        ],
    )
    for col in ["first_better_pass", "last_better_pass"]:
        frame[col] = frame[col].astype("Int64")
    frame.to_csv(TAB / "reuse.csv", index=False)
    # Human-readable CSV for every panel and every paper table.
    for name, frame, by in [("two", H, "n"), ("sweep", R, "key"), ("prefix", S, "key")]:
        passage(frame, [by]).to_csv(TAB / (name + "-times-ns.csv"))
    Z.groupby(["key", "method"])[
        ["setup", "query", "short", "long", "total", "peak_KiB", "probes"]
    ].median().to_csv(TAB / "linux.csv")


if __name__ == "__main__":
    validate()
    TAB.mkdir(parents=True, exist_ok=True)
    report()
    frame_tables()
    tables()
    print("PASS")
