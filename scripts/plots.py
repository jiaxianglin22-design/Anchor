"""Draw the nine plots from the experiment logs. Use function names to select plots."""

import sys

import matplotlib as mpl

mpl.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd
from evidence import HERE, H, K, R, U, X, ablate, csv, labels, paired, passage, validate
from matplotlib import font_manager as fm
from matplotlib.colors import LinearSegmentedColormap, to_hex, to_rgb
from matplotlib.lines import Line2D
from matplotlib.patches import Patch, Rectangle

OUT = HERE.parent / "work" / "figures"
EDIT = HERE.parent / "work" / "artwork"
DATA = EDIT / "data"
for path in (OUT, EDIT, DATA):
    path.mkdir(parents=True, exist_ok=True)
available = set(f.name for f in fm.fontManager.ttflist)
font = "Arial" if "Arial" in available else "DejaVu Sans"
roman = "Times New Roman" if "Times New Roman" in available else "STIXGeneral"
ink = "#151720"
gray = "#4A5162"
rule = "#C6CBDA"
indigo = "#4334C5"
indark = "#271F91"
orange = "#E94722"
red = "#B42711"
teal = "#008478"
jade = "#006556"
gold = "#EE9912"
orchid = "#BE3483"
blue = "#0074BC"
color = {
    "Fast": indigo,
    "Patch": orange,
    "Tier": teal,
    "OFold": orchid,
    "V": "#495668",
    "OT": "#C97A00",
}
marker = {"Fast": "o", "Patch": "s", "Tier": "^", "OFold": "D", "V": "X", "OT": "v"}
lineform = {
    "Fast": "-",
    "Patch": (0, (3.4, 1.4)),
    "Tier": "-",
    "OFold": (0, (3.5, 1.3, 1, 1.3)),
    "OT": (0, (1.8, 1.4)),
    "V": (0, (5.5, 1.8)),
}
mpl.rcParams.update(
    {
        "font.family": "sans-serif",
        "font.sans-serif": [font, "DejaVu Sans"],
        "font.size": 8.0,
        "font.weight": "normal",
        "text.color": ink,
        "axes.labelcolor": ink,
        "axes.titlecolor": ink,
        "axes.labelsize": 8.35,
        "axes.titlesize": 9.0,
        "axes.titleweight": "bold",
        "axes.linewidth": 0.65,
        "axes.edgecolor": "#2C3041",
        "axes.spines.top": True,
        "axes.spines.right": True,
        "xtick.color": ink,
        "ytick.color": ink,
        "xtick.labelsize": 7.4,
        "ytick.labelsize": 7.4,
        "legend.fontsize": 8.0,
        "xtick.major.width": 0.6,
        "ytick.major.width": 0.6,
        "xtick.major.size": 2.2,
        "ytick.major.size": 2.2,
        "xtick.major.pad": 2.25,
        "ytick.major.pad": 2.25,
        "legend.frameon": False,
        "legend.borderaxespad": 0,
        "legend.columnspacing": 1.25,
        "legend.handlelength": 1.65,
        "legend.handletextpad": 0.39,
        "legend.borderpad": 0.12,
        "figure.dpi": 300,
        "savefig.facecolor": "white",
        "mathtext.fontset": "stix",
        "axes.unicode_minus": True,
        "svg.fonttype": "none",
        "svg.hashsalt": "anchor-v2",
        "pdf.fonttype": 42,
        "ps.fonttype": 42,
        "pdf.compression": 6,
        "axes.axisbelow": True,
    }
)
mpl.rcParams["pdf.fonttype"] = 42
mpl.rcParams["svg.fonttype"] = "none"
# Sizes in PostScript points, measured at the final PVLDB column widths.
DOUBLE_WIDTH_MM = 178.152778
SINGLE_WIDTH_MM = 84.666667
DOUBLE = round(DOUBLE_WIDTH_MM * 72 / 25.4, 3)
SINGLE = round(SINGLE_WIDTH_MM * 72 / 25.4, 3)


def positive(*fields):
    for field in fields:
        x = np.asarray(field, dtype=float)
        if np.any(x <= 0) or not np.isfinite(x).all():
            raise ValueError("A logarithmic axis requires finite, strictly positive data.")


def layout(w, h):
    return plt.figure(figsize=(w / 72, h / 72), dpi=300)


def axes(f, x, y, w, h):
    fw, fh = f.get_size_inches() * 72
    return f.add_axes([x / fw, y / fh, w / fw, h / fh])


def rowaxes(f, n, x, y, w, h, gutter):
    fw, fh = f.get_size_inches() * 72
    return f.subplots(
        1,
        n,
        gridspec_kw={
            "left": x / fw,
            "right": (x + n * w + (n - 1) * gutter) / fw,
            "bottom": y / fh,
            "top": (y + h) / fh,
            "wspace": gutter / w,
        },
    )


def canvas(h, w=SINGLE):
    f = layout(w, h)
    a = axes(f, 0, 0, w, h)
    a.set_xlim(0, w)
    a.set_ylim(h, 0)
    a.set_axis_off()
    return f, a


def rect(a, x, y, w, h, bg, ec="none", lw=0.5, z=1, **kwargs):
    a.add_patch(Rectangle((x, y), w, h, facecolor=bg, edgecolor=ec, lw=lw, zorder=z, **kwargs))


def txt(a, x, y, s, c=ink, size=8, bold=False, ha="center", z=6, **kwargs):
    return a.text(
        x,
        y,
        s,
        color=c,
        fontsize=size,
        va="center",
        ha=ha,
        fontweight="bold" if bold else "normal",
        zorder=z,
        **kwargs,
    )


def seg(a, x, y, xx, yy, c=rule, w=0.7, ls="-", z=2, **kwargs):
    return a.plot(
        [x, xx],
        [y, yy],
        color=c,
        linewidth=w,
        linestyle=ls,
        solid_capstyle="butt",
        zorder=z,
        **kwargs,
    )[0]


def dot(a, x, y, c, ms=4, mk="o", mec="white", mew=0.55, z=5, **kwargs):
    return a.plot(
        x, y, marker=mk, ms=ms, mfc=c, mec=mec, mew=mew, lw=0, ls="none", zorder=z, **kwargs
    )[0]


def subcaption(f, x, y, s):
    fw, fh = f.get_size_inches() * 72
    return f.text(
        x / fw, y / fh, s, fontsize=9.0, ha="center", va="center", family=roman, weight="bold"
    )


def grid(a, axis="y"):
    a.grid(True, axis=axis, color=rule, linewidth=0.46, linestyle=(0, (2.5, 1.75)))
    a.tick_params(which="minor", length=0)


def legend(f, handles, y, **kwargs):
    _, fh = f.get_size_inches() * 72
    return f.legend(
        handles=handles,
        loc="center",
        bbox_to_anchor=(0.5, y / fh),
        ncol=len(handles),
        frameon=False,
        **kwargs,
    )


def export(f, name):
    if round(f.get_figwidth() * 72, 2) not in (SINGLE, DOUBLE):
        raise ValueError("Artwork width differs from its publication target.")
    f.canvas.draw()
    f.savefig(
        OUT / (name + ".pdf"), metadata={"CreationDate": None, "ModDate": None, "Title": name}
    )
    f.savefig(EDIT / (name + ".svg"), metadata={"Date": None, "Title": name})
    f.savefig(EDIT / (name + ".png"), dpi=360)
    plt.close(f)
    print("Exported", name, flush=True)


def lead_data():
    t = R.query('key=="wave10" and method=="Fast" and q==900 and round==0').sort_values("k")
    assert (
        t.f.nunique() == 1
        and t.f.iloc[0] == 9000000
        and t.k.tolist() == [2**i for i in range(13)]
    )
    assert t.loc[t.k.isin([1, 256, 512]), ["z", "probes"]].values.tolist() == [
        [75684, 27424],
        [16, 50],
        [1, 2],
    ]
    t[["k", "f", "z", "probes"]].to_csv(DATA / "fixed-hits.csv", index=False)
    positive(t.k, t.f, t.z, t.probes)
    return t


def opening():
    t = lead_data()
    x = np.arange(len(t))
    f = layout(SINGLE, 146)
    a = axes(f, 34, 27, 197, 103)
    a.set_yscale("log")
    a.set_ylim(0.42, 1.95e7)
    a.set_xlim(-0.5, 12.5)
    a.set_yticks(
        [1, 10, 100, 1e3, 1e4, 1e5, 1e6, 1e7],
        ["1", "10", "100", "1k", "10k", "100k", "1M", "10M"],
    )
    a.set_xticks(x[::2], ["1", "4", "16", "64", "256", "1,024", "4,096"])
    grid(a)
    a.set_ylabel("Count", labelpad=1.7)
    a.set_xlabel("Maximum gap k (positions)", labelpad=2.05)
    a.fill_between(x, t.z, t.f, color="#72DBC9", alpha=0.40, linewidth=0, zorder=1)
    h = a.plot(x, t.f, color=jade, lw=1.25, ls=(0, (4, 1.35)), label="Hits", zorder=2)[0]
    q = a.plot(
        x,
        t.z,
        color=orange,
        lw=1.52,
        marker="s",
        ms=4.7,
        mec="white",
        mew=0.52,
        label="Sessions",
        zorder=4,
    )[0]
    b = a.plot(
        x,
        t.probes,
        color=indigo,
        lw=1.55,
        marker="o",
        ms=4.6,
        mec="white",
        mew=0.5,
        label="Fast probes",
        zorder=5,
    )[0]
    legend(f, [h, q, b], 139, columnspacing=1.45)
    txt(a, 11.88, 2.3e6, "9,000,000", jade, 8.0, True, "right")
    txt(a, 0.21, 3.72e5, "75,684", red, 8.0, True, "left")
    txt(a, 8.73, 288, "50 probes", indark, 8.0, True, "left")
    seg(a, 8.1, 77, 8.59, 244, indark, 0.7)
    txt(a, 7.17, 2.94, "16 sessions", red, 8.0, True, "right")
    seg(a, 7.31, 3.39, 7.82, 12, red, 0.7)
    export(f, "fixed-hits")


def stackrow():
    keys = [8, 2, 5, 7, 7, 1, 4]
    active = []
    bits = []
    op = []
    h = []
    ranks = []

    def pop():
        bits.append(0)
        op.append(None)
        h.append(len(active))
        active.pop()

    for i, v in enumerate(keys):
        while active and active[-1] < v:
            pop()
        op.append(i)
        bits.append(1)
        h.append(len(active))
        ranks.append(len(bits) - 1)
        active.append(v)
    while active:
        pop()
    l, r = ranks[1], ranks[6]
    w = min(range(l, r + 1), key=lambda j: (h[j], -j))
    assert op[w] == 3 and sum(bits[:w]) == 3 and h[w] == 1
    f, a = canvas(114)
    x = lambda i: 44 + 13.89 * i
    y = lambda t: 108 - t * 10
    # Every column represents one operation. Key indices occur at pushes only.
    rect(a, x(l) - 6.9, 12, x(r) - x(l) + 13.8, 100, "#E9EBFF")
    rect(a, x(w) - 6.9, 12, 13.8, 100, "#FFE0CC")
    seg(a, 1, 12, 232, 12, ink, 0.65)
    seg(a, 1, 42, 232, 42, ink, 0.55)
    seg(a, x(l) - 6.9, 11.5, x(r) + 6.9, 11.5, indark, 1.25)
    txt(a, (x(l) + x(r)) / 2, 5.5, "Query range [1, 6]", indark, 8.2, True)
    for yy, label in [(19.5, "Index"), (34.5, "Key"), (52, "Bit")]:
        txt(a, 1, yy, label, ink, 8.0, False, "left")
    for i, k in enumerate(op):
        inspan = l <= i <= r
        c = red if i == w else (indark if inspan else gray)
        if k is not None:
            txt(a, x(i), 19.5, str(k), c, 8.05, i == w)
            txt(a, x(i), 34.5, str(keys[k]), c, 8.6, True)
        else:
            seg(a, x(i) - 2.1, 19.5, x(i) + 2.1, 19.5, "#8B92A8", 0.65)
            seg(a, x(i) - 2.1, 34.5, x(i) + 2.1, 34.5, "#8B92A8", 0.65)
        bg = ("#CA340F" if i == w else indigo if inspan else gray) if bits[i] else "#D5DAE7"
        rect(a, x(i) - 6.45, 45.1, 12.9, 13.55, bg)
        txt(a, x(i), 52, str(bits[i]), "white" if bits[i] else ink, 8.4, True)
    txt(a, 6, 88, "Height", ink, 8.1, False, rotation=90, rotation_mode="anchor")
    for v in range(5):
        yy = y(v)
        txt(a, 31, yy, str(v), gray, 7.3, False, "right")
        seg(a, 37, yy, 232, yy, "#BBC1D3" if v else ink, 0.5, ls=(0, (2.1, 1.8)) if v else "-")
    for i, hh in enumerate(h):
        c = orange if i == w else indigo if l <= i <= r else gray
        if hh:
            rect(a, x(i) - 4.7, y(hh), 9.4, y(0) - y(hh), c, z=3)
        else:
            dot(a, x(i), y(hh), gray, 3.1, "o")
    seg(a, x(l) - 6.9, y(1), x(r) + 6.9, y(1), red, 0.95, (0, (2.7, 1.6)), z=4)
    for i in range(l, r + 1):
        if h[i] == 1:
            dot(
                a,
                x(i),
                y(1),
                red if i == w else "white",
                5.3 if i == w else 3.6,
                "D" if i == w else "o",
                red,
                0.8,
            )
    export(f, "stack-row")


def hardcase():
    b = 4
    t = 2
    k = 18
    # For g=0, assign rows j=0 and j=2 to candidates outside this excerpt.
    u = [3, 1, 4]
    starts = [20, 40, 60]
    vals = {3: 0}
    for i, l in enumerate(starts):
        for j in range(3):
            vals[l + 2 - j] = j + 1 + int(u[j] == i)
        vals[l + 3] = 1
    hits = sorted(q for q, v in vals.items() if v <= t)
    assert hits == [3, 21, 22, 23, 42, 43, 61, 62, 63]
    gaps = [(p, q) for p, q in zip(hits, hits[1:]) if p // b != q // b]
    assert [v - u for u, v in gaps] == [18, 19, 18]
    f, a = canvas(105)
    xp = {3: 11}
    txt(a, 11, 6.25, "Start", ink, 7.8, True)
    seg(a, 1.5, 13, 20.5, 13, ink, 0.7)
    for i, l in enumerate(starts):
        cx = 55 + 73.5 * i
        for r in range(b):
            xp[l + r] = cx + (r - 1.5) * 13.8
        txt(a, cx, 6.25, "Candidate " + str(i), red if i == 1 else ink, 8.05, True)
        seg(a, cx - 27.3, 13, cx + 27.3, 13, red if i == 1 else ink, 1.05 if i == 1 else 0.7)
    for p, x in xp.items():
        c = red if p == 41 else gray
        txt(a, x, 21, str(p), c, 7.55, p == 41)
        rect(
            a, x - 6.55, 28.8, 13.1, 15.2, red if p == 41 else indigo if p in hits else "#E5E9F2"
        )
        txt(a, x, 36.5, str(vals[p]), "white" if p in hits or p == 41 else gray, 8.95, True)
    for u, v in gaps:
        x0, x1 = xp[u], xp[v]
        y = 59
        c = red if v - u > k else jade
        seg(a, x0, 45, x0, y + 2.8, c, 0.77)
        seg(a, x1, 45, x1, y + 2.8, c, 0.77)
        seg(a, x0, y, x1, y, c, 1.27)
        txt(a, (x0 + x1) / 2, y + 8.5, str(v - u), c, 8.8, True)
    for l, r, s in [(3, 23, "[3, 23]"), (42, 63, "[42, …]")]:
        x0, x1 = xp[l], xp[r]
        rect(a, x0 - 6.6, 78, x1 - x0 + 13.2, 15.1, indigo)
        txt(a, (x0 + x1) / 2, 85.55, s, "white", 8.45, True)
    seg(a, xp[63] + 6.6, 85.55, 239, 85.55, indigo, 1.55, (0, (2, 1.45)))
    seg(a, xp[23] + 7, 85.55, xp[42] - 7, 85.55, red, 0.85, (0, (2, 1.5)))
    txt(a, (xp[23] + xp[42]) / 2, 99, "Cut (23, 42)", red, 8.1, True)
    export(f, "two-sessions")


def tails():
    f = layout(DOUBLE, 174)
    panels = rowaxes(f, 4, 38, 41, 108, 112, 10)
    rows = []
    assert len(X) == 5296 and (X.z > 0).all()
    for j, m in enumerate(["Fast", "Patch", "Tier", "OFold"]):
        a = panels[j]
        z = X.z.values
        p = X[m + "_probes"].values
        c = color[m]
        positive(z)
        assert p.min() >= 0 and int(sum(p > 4 * z)) == [0, 0, 469, 3229][j]
        u = z
        a.set_xscale("log")
        a.set_xlim(0.52, 4e5)
        a.set_xticks([1, 10, 100, 1e3, 1e4, 1e5], ["1", "10", "100", "1k", "10k", "100k"])
        y = p
        # The y-axis uses log(1+B) to retain all 474 zero-probe Tier queries.
        if j == 2:
            assert np.sum(p == 0) == 474
        a.set_yscale("function", functions=(np.log1p, np.expm1))
        a.set_ylim(-0.45, 5e5)
        a.set_yticks([0, 10, 100, 1e3, 1e4, 1e5], ["0", "10", "100", "1k", "10k", "100k"])
        v = np.geomspace(0.52, 4e5, 120)
        yb = 4 * v
        a.fill_between(v, yb, 5e5, ec="none", color="#FFF0D6", zorder=0)
        a.plot(v, yb, color=ink, ls=(0, (3, 1.4)), lw=0.92, zorder=5)
        grid(a, "y")
        if j:
            a.tick_params(labelleft=False)
        else:
            a.set_ylabel("Source probes B", labelpad=1.3)
        xy, cnt = np.unique(np.c_[u, y], axis=0, return_counts=True)
        assert cnt.sum() == len(X) and np.max(y) < a.get_ylim()[1] and max(u) < a.get_xlim()[1]
        a.scatter(*xy.T, s=5 * np.log2(1 + cnt), c=c, alpha=0.62, edgecolors="none", zorder=4)
        rows.append(
            pd.DataFrame({"method": m, "sessions": xy[:, 0], "probes": xy[:, 1], "queries": cnt})
        )
        a.set_xlabel("Reported sessions z", labelpad=1.1)
        txt(
            a, 1.05, 2.23e5, format((p > 4 * z).sum(), ",") + " above 4z", ink, 8.05, True, "left"
        )
        subcaption(f, 92 + j * 118, 8, "(" + "abcd"[j] + ")  " + m)
    pd.concat(rows).to_csv(DATA / "probe-tail.csv", index=False)
    legend(
        f,
        [
            Line2D([], [], color=ink, ls=(0, (3, 1.4)), lw=1.0, label="B = 4z"),
            Patch(facecolor="#FFF0D6", ec="#C29C68", lw=0.55, label="B > 4z"),
            Line2D(
                [],
                [],
                color=gray,
                marker="o",
                lw=0,
                ms=4.1,
                label="Area proportional to log(1 + query count)",
            ),
        ],
        166,
        columnspacing=1.8,
    )
    export(f, "probe-tail")


def fixedsize():
    cols = ["Fast", "Patch", "Tier", "OFold"]
    w = csv("witness").pivot(index="blocks", columns="method", values="reads")[cols]
    u = H.groupby(["n", "method"]).probes.median().unstack()[cols]
    vt = passage(H, ["n"]).div(1000)
    pos = ["41k", "164k", "656k", "2.6M", "10.5M"]
    flags = H[H.method.eq("OFold")].groupby("n").fallback.first().values
    assert list(flags) == [0, 1, 1, 1, 1]
    assert w.index.tolist() == [1, 4, 5, 64, 1024]
    assert np.all(w.Fast == 2) and np.all(w.Tier == w.index)
    assert np.all(u.Fast == 8) and np.all(u.Patch == 8) and np.all(u.Tier == 258)
    assert H.groupby("n").id.nunique().eq(63).all()
    pd.concat(
        [w.rename_axis("size"), u.rename_axis("size")],
        keys=["blocks", "positions"],
        names=["unit", "size"],
    ).to_csv(DATA / "fixed-output-probes.csv")
    times = vt.groupby(level=0)
    times.quantile([0.25, 0.5, 0.75]).rename_axis(["positions", "quantile"]).to_csv(
        DATA / "fixed-output-us.csv"
    )
    positive(w, u, vt)
    f = layout(DOUBLE, 164)
    panels = rowaxes(f, 3, 35.8, 41, 130, 103, 34)
    x = np.arange(5)
    for j, a in enumerate(panels):
        grid(a)
        a.set_xlim(-0.51, 4.51)
        a.set_xticks(x, ["1", "4", "5", "64", "1,024"] if j == 0 else pos)
        a.set_xlabel("Source blocks" if j == 0 else "Column size (positions)", labelpad=1.8)
        subcaption(
            f,
            100.8 + 164 * j,
            6.0,
            [
                "(a)  One session, alternating values",
                "(b)  Two sessions, median probes",
                "(c)  Two sessions, retrieval time",
            ][j],
        )
        if j == 2:
            continue
        a.set_yscale("function", functions=(np.log1p, np.expm1))
        a.set_ylim(0, 2360)
        a.set_yticks([0, 1, 4, 16, 64, 256, 1024], ["0", "1", "4", "16", "64", "256", "1,024"])
        if not j:
            a.set_ylabel("Probes per query", labelpad=1.25)
        v = [w, u][j]
        for i, m in enumerate(cols):
            color0 = color[m]
            for idx, val in enumerate(v[m]):
                xx = x[idx] + 0.186 * (i - 1.5)
                fallback = j == 1 and m == "OFold" and flags[idx]
                style = (
                    {"fc": "white", "ec": orchid, "lw": 0.98}
                    if fallback
                    else {"fc": color0, "ec": color0, "lw": 0.32}
                )
                a.bar(xx, val, width=0.156, **style, zorder=3)
        if j == 0:
            txt(a, 4.09, 1490, "1,024", jade, 7.25, True)
        else:
            txt(a, 0.1, 406, "258", jade, 7.25, True)
            txt(a, 3.81, 11.85, "8", indark, 7.5, True)
    c = panels[2]
    c.set_yscale("log")
    c.set_ylim(48, 710000)
    c.set_yticks([100, 1000, 10000, 100000], ["100", "1k", "10k", "100k"])
    c.set_ylabel("Time for 63 queries (µs)", labelpad=1.3)
    offsets = [-0.20, 0, 0.0, 0.20, 0, 0]
    for i, m in enumerate(cols + ["OT", "V"]):
        lo, med, hi = (times.quantile(q)[m].to_numpy() for q in [0.25, 0.5, 0.75])
        assert (
            (lo <= med).all()
            and (med <= hi).all()
            and min(lo) >= c.get_ylim()[0]
            and max(hi) < c.get_ylim()[1]
        )
        xx = x + offsets[i]
        if m != "OFold":
            c.plot(xx, med, c=color[m], ls=lineform[m], lw=1.17, zorder=2)
        else:
            c.plot(xx[1:], med[1:], c=color[m], ls="--", lw=1.0, zorder=2)
        c.vlines(xx, lo, hi, colors=color[m], lw=1.34, zorder=3)
        for j in range(len(xx)):
            hollow = m == "OFold" and j > 0
            dot(
                c,
                xx[j],
                med[j],
                "white" if hollow else color[m],
                4.25,
                marker[m],
                orchid if hollow else "white",
                0.9 if hollow else 0.45,
            )
    handles = [
        Line2D(
            [],
            [],
            marker=marker[m],
            ms=5.1,
            color=color[m],
            mec="white",
            mew=0.4,
            ls=lineform[m],
            lw=1.25,
            label=m,
        )
        for m in cols + ["OT", "V"]
    ]
    handles.append(
        Patch(facecolor="white", edgecolor=orchid, lw=0.98, label="OFold fallback (open marks)")
    )
    legend(f, handles, 156, columnspacing=1.65)
    export(f, "fixed-output")


def runmerge():
    f = layout(SINGLE, 150)
    a = axes(f, 36, 27, 194, 105)
    t = passage(U, ["key", "k"])
    ratios = t.Runs / t.Fast
    x = np.arange(13)
    positive(U.k, U.ns, ratios)
    assert ratios.groupby(["key", "k"]).size().eq(8).all()
    ratios.groupby(["key", "k"]).quantile([0.25, 0.5, 0.75]).rename_axis(
        ["key", "k", "quantile"]
    ).rename("Runs/Fast").to_csv(DATA / "run-merge.csv")
    a.set_yscale("log", base=2)
    a.set_ylim(0.108, 85)
    a.set_xlim(-0.36, 12.46)
    a.set_yticks(
        [0.125, 0.25, 0.5, 1, 2, 4, 8, 16, 32, 64],
        ["0.125", "0.25", "0.5", "1", "2", "4", "8", "16", "32", "64"],
    )
    a.set_xticks(x[::2], ["1", "4", "16", "64", "256", "1,024", "4,096"])
    a.tick_params(which="minor", length=0)
    for v in [4, 16, 0.25]:
        a.axhline(v, color=rule, ls=(0, (2, 1.4)), lw=0.55, zorder=1)
    a.axhspan(1, 85, ec="none", fc="#EEEAFF", zorder=-2)
    a.axhspan(0.108, 1, ec="none", fc="#FFF1D9", zorder=-2)
    a.axhline(1, color=ink, ls=(0, (3, 1.6)), lw=0.9, zorder=1)
    hh = []
    for key, col, mark, ls in [
        ("grid10", teal, "s", (0, (4.5, 1.8))),
        ("wave10", "#CF1D62", "o", "-"),
        ("market10", indigo, "^", (0, (2.2, 1.25))),
    ]:
        g = ratios.loc[key].groupby(level=0)
        med = g.median()
        assert np.array_equal(np.log2(med.index.to_numpy()), x)
        lo, hi = g.quantile(0.25).to_numpy(), g.quantile(0.75).to_numpy()
        assert min(lo) > a.get_ylim()[0] and max(hi) < a.get_ylim()[1]
        a.fill_between(x, lo, hi, color=col, alpha=0.33, lw=0, zorder=2)
        hh.append(
            a.plot(
                x,
                med.to_numpy(),
                color=col,
                marker=mark,
                ms=4.5 if mark == "^" else 4.2,
                lw=1.42,
                mew=0.45,
                mec="white",
                linestyle=ls,
                label=labels[key],
                zorder=4,
            )[0]
        )
    legend(f, hh, 142, columnspacing=2.0)
    a.set_ylabel("Time ratio (Runs / Fast)", labelpad=1.45)
    a.set_xlabel("Maximum gap k (positions)", labelpad=1.75)
    txt(a, 0.09, 5.64, "Favors Fast", indark, 8.15, True, "left")
    txt(a, 8.25, 0.177, "Favors Runs", "#835000", 8.0, True, "left")
    txt(a, 11.57, 45.25, "45.27×", "#AD124C", 8.25, True, "right")
    export(f, "run-merge")


def changes():
    # Every cell is a paired within-column ratio. Its miniature interval stays on
    # a common log scale from 0.2 to 2.5, independently of the colour scale.
    ratios = [
        paired("R8", "setup", "Fast", "Anchor"),
        paired("R8", "total", "Fast", "Anchor"),
        paired("R9", "short", "Patch", "Fast"),
        paired("R9", "query", "Patch", "Fast"),
        ablate(1),
        ablate(2),
        ablate(3),
    ]
    names = ["Setup", "Batch", "k < 127", "All gaps", "Mask", "+ Skip", "+ Scan"]
    raw = []
    for j, d in enumerate(ratios):
        assert list(d.index) == K and d.shape == (13, [3, 3, 6, 6, 8, 8, 8][j])
        for key, row in d.iterrows():
            q1, m, q3 = row.quantile([0.25, 0.5, 0.75])
            raw.append(dict(metric=names[j], key=key, rounds=len(row), q1=q1, median=m, q3=q3))
    mat = pd.DataFrame(raw)
    mat.to_csv(DATA / "paired.csv", index=False)
    assert mat.q1.min() > 0.20 and mat.q3.max() < 2.5 and mat["median"].between(0.2, 1.2).all()
    positive(mat.q1, mat.q3, mat["median"])
    cmap = LinearSegmentedColormap.from_list(
        "time",
        [
            (0, "#301A70"),
            (0.18, "#6135BB"),
            (0.33, "#1759BB"),
            (0.49, "#0099BD"),
            (0.665, "#89E5C9"),
            (0.8, "#F5FCEE"),
            (1, "#F68D34"),
        ],
        N=501,
    )

    def fill(v):
        return to_hex(cmap(float(v - 0.20)))

    def textcolor(c):
        rgb = np.array(to_rgb(c))
        luma = np.dot(
            np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4),
            [0.2126, 0.7152, 0.0722],
        )
        wc, bc = 1.05 / (luma + 0.05), (luma + 0.05) / 0.05
        assert max(wc, bc) > 4.5
        return "white" if wc > bc else "#000000"

    f, a = canvas(207, DOUBLE)
    width = 30.3
    start = 104.2
    X0 = lambda i: start + i * width + 4.7 * (i >= 9)
    Y0 = lambda j: 29 + j * 20 + 3.5 * (j >= 2) + 3.5 * (j >= 4)
    for j, key in enumerate(K):
        txt(a, X0(j) + width * 0.5, 21.5, labels[key], ink, 7.55, False)
    for lo, hi, s in [(0, 8, "Regular suite"), (9, 12, "Scale suite")]:
        left, right = X0(lo), X0(hi) + width - 1
        txt(a, (left + right) / 2, 6.5, s, ink, 8.75, True, family=roman)
        seg(a, left, 12.5, right, 12.5, ink, 0.68)
    for lo, hi, letter, meth, desc in [
        (0, 1, "a", "Fast / Anchor", "Wall time"),
        (2, 3, "b", "Patch / Fast", "Retrieval"),
        (4, 6, "c", "Stages / Fast", "CPU only"),
    ]:
        y0, y1 = Y0(lo), Y0(hi) + 19
        txt(
            a,
            1,
            (y0 + y1) / 2 - 5.7,
            "(" + letter + ")  " + meth,
            ink,
            8.1,
            True,
            "left",
            family=roman,
        )
        txt(a, 1, (y0 + y1) / 2 + 5.95, desc, gray, 7.7, False, "left")
        seg(a, 1, y0, 101, y0, ink, 0.56)
    seg(a, 1, Y0(6) + 19, 101, Y0(6) + 19, ink, 0.56)
    for j, name in enumerate(names):
        y = Y0(j)
        txt(a, 99.4, y + 9.7, name, ink, 7.8, False, "right")
        for i in range(13):
            row = raw[13 * j + i]
            q1 = row["q1"]
            m = row["median"]
            q3 = row["q3"]
            x = X0(i)
            bg = fill(m)
            fg = textcolor(bg)
            rect(a, x, y, width - 1.0, 19.0, bg)
            txt(a, x + (width - 1.0) / 2, y + 6.06, f"{m:.2f}", fg, 8.45, True)

            def xx(q, x=x):
                return x + 2.7 + np.log(q / 0.20) / np.log(12.5) * (width - 6.4)

            yp = y + 14.3
            seg(a, xx(0.2), yp, xx(2.5), yp, fg, 0.38, alpha=0.36)
            seg(a, xx(1), yp - 1.9, xx(1), yp + 1.9, fg, 0.59, alpha=0.78)
            seg(a, xx(q1), yp, xx(q3), yp, fg, 1.36)
            dot(a, xx(m), yp, fg, 2.85, "o", bg, 0.25)
    txt(a, 1, 186, "Time ratio", ink, 8.1, True, "left")
    for i in range(120):
        rect(a, 48 + 1.40 * i, 182.6, 2.4 if i < 119 else 1.4, 7.5, fill(0.20 + (i + 0.5) / 120))
    for q in [0.20, 0.4, 0.6, 0.8, 1.0, 1.20]:
        x = 48 + (q - 0.20) * 168
        seg(a, x, 190.2, x, 192.0, ink, 0.59)
        txt(a, x, 198.25, f"{q:.1f}", ink, 7.45)
    seg(a, 238, 190.2, 288, 190.2, ink, 0.45, alpha=0.65)
    seg(a, 249, 190.2, 267, 190.2, ink, 1.6)
    dot(a, 258, 190.2, ink, 3.95, "o", ink, 0.2)
    seg(a, 269.86, 186.2, 269.86, 194.2, ink, 0.75)
    txt(
        a, 297, 184.6, "Median and interquartile range within each cell", ink, 7.85, False, "left"
    )
    txt(a, 297, 196.2, "Shared log scale from 0.2 to 2.5, tick at 1", gray, 7.8, False, "left")
    export(f, "paired")


def gaps():
    f = layout(DOUBLE, 195)
    panels = rowaxes(f, 3, 42, 61, 141, 111, 16)
    positive(R.k, R.ns)
    g = passage(R, ["key", "k"]) / 1e6
    count = (
        R.query('method=="Fast" and round==0').groupby(["key", "k"])[["f", "z", "probes"]].sum()
    )
    assert (count.groupby("key").f.nunique() == 1).all()
    assert count.loc["wave10"].z.iloc[[0, 8, 9, -1]].tolist() == [334468, 20264, 3948, 291]
    assert count.loc["market10"].z.iloc[-1] == 65
    count.to_csv(DATA / "gap-sweep-output.csv")
    g.groupby(["key", "k"]).quantile([0.25, 0.50, 0.75]).rename_axis(
        ["key", "k", "quantile"]
    ).to_csv(DATA / "gap-sweep-ms.csv")
    cmap = LinearSegmentedColormap.from_list(
        "session_count", ["#FFF2AC", "#FCA149", "#E43C53", "#A21569", "#431567"], N=512
    )

    def tone(v):
        return to_hex(cmap((np.log10(v) - 1) / 5))

    x = np.arange(13)
    methods = ("V", "OT", "Tier", "OFold", "Fast", "Patch")
    for j, (a, k) in enumerate(zip(panels, K[9:12])):
        a.set_yscale("log")
        a.set_xlim(-0.5, 12.5)
        a.set_ylim(0.009, 105)
        a.set_xticks(x[::3], ["1", "8", "64", "512", "4,096"])
        a.set_yticks([0.01, 0.1, 1, 10, 100], ["0.01", "0.1", "1", "10", "100"])
        if j == 0:
            a.set_ylabel("Time for three queries (ms)", labelpad=1.25)
        else:
            a.tick_params(labelleft=False)
        grid(a)
        q = g.loc[k].groupby(level=0)
        assert np.array_equal(np.log2(q.median().index), x)
        for m in methods:
            med = q.median()[m].to_numpy()
            lo = q.quantile(0.25)[m].to_numpy()
            hi = q.quantile(0.75)[m].to_numpy()
            positive(lo, med, hi)
            assert (
                np.all(lo <= med)
                and np.all(med <= hi)
                and min(lo) > a.get_ylim()[0]
                and max(hi) < a.get_ylim()[1]
            )
            a.fill_between(x, lo, hi, alpha=0.23, color=color[m], lw=0, zorder=1)
            a.plot(
                x,
                med,
                color=color[m],
                lw=1.35 if m in ["Patch", "Fast"] else 1.12,
                ls=lineform[m],
                marker=marker[m],
                ms=4.9 if m == "Fast" else 2.9 if m == "Patch" else 3.95,
                markerfacecolor="white" if m == "Fast" else color[m],
                markeredgecolor=indigo if m == "Fast" else "white",
                markeredgewidth=0.78 if m == "Fast" else 0.36,
                zorder=3,
            )
        for i, z in enumerate(count.loc[k].z):
            rect(
                a,
                (i + 0.018) / 13,
                -0.232,
                0.964 / 13,
                0.087,
                tone(z),
                z=4,
                transform=a.transAxes,
                clip_on=False,
            )
        for i in x[::3]:
            txt(
                a,
                (i + 0.5) / 13,
                -0.30,
                format(count.loc[k].z.iloc[i], ","),
                ink,
                7.3,
                False,
                transform=a.transAxes,
                clip_on=False,
            )
        subcaption(f, 112.5 + j * 157, 8.75, "(" + "abc"[j] + ")  " + labels[k])
    hh = [
        Line2D(
            [],
            [],
            color=color[m],
            label=m,
            ls=lineform[m],
            marker=marker[m],
            lw=1.35,
            markersize=5.25,
            mfc="white" if m == "Fast" else color[m],
            mec=indigo if m == "Fast" else "white",
            mew=0.9 if m == "Fast" else 0.38,
        )
        for m in methods
    ]
    f.legend(
        handles=hh,
        loc="center",
        bbox_to_anchor=(0.27, 185 / 195),
        ncol=len(hh),
        columnspacing=1.05,
        handlelength=1.45,
        frameon=False,
    )
    f.text(31 / 505, 52 / 195, "Gap k", ha="right", va="center", fontsize=7.7)
    f.text(31 / 505, 34 / 195, "Output", ha="right", va="center", fontsize=7.7)
    f.text(316 / 505, 185 / 195, "Sessions", ha="right", va="center", fontsize=8)
    for i in range(100):
        f.add_artist(
            Rectangle(
                ((328 + 1.65 * i) / 505, 187 / 195),
                (2.65 if i < 99 else 1.65) / 505,
                6.1 / 195,
                transform=f.transFigure,
                fc=tone(10 ** (1 + (i + 0.5) * 0.05)),
                ec="none",
            )
        )
    for i, lab in enumerate(["10", "100", "1k", "10k", "100k", "1M"]):
        f.text((328 + i * 33) / 505, 181 / 195, lab, ha="center", va="center", fontsize=7.2)
    export(f, "gap-sweep")


def gridcase():
    v = csv("grid-trace")
    t = v.relative_s.to_numpy()
    q = v.frequency_hz.to_numpy()
    assert t.tolist() == list(range(-4, 21)) and v.position.sub(t).eq(1231741).all()
    assert (q < 49.8).tolist() == v.below.astype(bool).tolist()
    assert q[t == 1].item() == 49.8
    gap = csv("grid-sweep")
    assert gap.shape == (52, 8) and (gap.probes <= 4 * gap.z).all()
    assert gap.groupby(["side", "k"]).z.nunique().eq(1).all()
    h = t[q < 49.8]
    groups = lambda k: [(s[0], s[-1]) for s in np.split(h, np.flatnonzero(np.diff(h) > k) + 1)]
    assert groups(1) == [(0, 0), (2, 16)] and groups(2) == [(0, 16)]
    f = layout(SINGLE, 136)
    a = axes(f, 43, 58, 190, 75)
    a.set_xlim(-4.56, 20.56)
    a.set_ylim(49.7865, 49.808)
    a.set_yticks([49.788, 49.794, 49.8, 49.806], ["49.788", "49.794", "49.800", "49.806"])
    a.set_ylabel("Frequency (Hz)", labelpad=1.0)
    a.set_xticks([-4, 0, 4, 8, 12, 16, 20])
    a.axhline(49.8, c=gray, ls=(0, (3, 1.6)), lw=0.8, zorder=1)
    a.fill_between(t, 49.8, q, where=q < 49.8, interpolate=True, color="#FFCAA8", lw=0, zorder=1)
    a.fill_between(t, 49.8, q, where=q >= 49.8, interpolate=True, color="#AFEDE1", lw=0, zorder=1)
    a.plot(t, q, color=ink, lw=1.12, zorder=3)
    for m, cc, mk in [(q < 49.8, orange, "o"), (q >= 49.8, teal, "s")]:
        dot(a, t[m], q[m], cc, 4.2, mk, "white", 0.48)
    dot(a, 1, 49.8, "white", 5.05, "s", jade, 1)
    seg(a, 1.26, 49.801, 2.9, 49.804, jade, 0.85)
    txt(a, 3.25, 49.8046, "49.800 Hz at +1 s", jade, 7.9, True, "left")
    for k, y in [(1, -0.337), (2, -0.528)]:
        c = blue if k == 1 else indigo
        txt(
            a,
            -5.65,
            y,
            "k = " + str(k),
            ink,
            8,
            True,
            "right",
            transform=a.get_xaxis_transform(),
            clip_on=False,
        )
        for l, r in groups(k):
            rect(
                a,
                l - 0.45,
                y - 0.076,
                r - l + 0.90,
                0.152,
                c,
                z=5,
                transform=a.get_xaxis_transform(),
                clip_on=False,
            )
            label = str(l) if l == r else f"[{l}, {r}]"
            txt(
                a,
                (l + r) / 2,
                y,
                label,
                "white",
                7.8,
                True,
                transform=a.get_xaxis_transform(),
                clip_on=False,
            )
    f.text(
        138 / 240,
        5.9 / 136,
        "Time relative to the first dip (s)",
        ha="center",
        va="center",
        fontsize=8.2,
    )
    export(f, "grid-trace")


if __name__ == "__main__":
    validate()
    for fun in [opening, stackrow, hardcase, tails, fixedsize, runmerge, changes, gaps, gridcase]:
        if len(sys.argv) == 1 or fun.__name__ in sys.argv:
            fun()
