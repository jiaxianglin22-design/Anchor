"""Rebuild campaign summaries and compare the ordered sessions to an independent scan."""

import argparse
import csv
import hashlib
import json
import math
import tempfile
import zipfile
from collections import defaultdict
from pathlib import Path
from statistics import median

import numpy as np
from bundle import RESULTS, ROOT, unpack

cli = argparse.ArgumentParser()
cli.add_argument("--work", type=Path, default=ROOT / "work")
cli.add_argument(
    "--out", type=Path, default=ROOT / "work" / "verified", help="New output folder."
)
cli.add_argument("--logs-only", action="store_true")
args = cli.parse_args()
if not __debug__:
    raise RuntimeError("Do not disable assertions.")
base = args.work.resolve()
out = args.out.resolve()
out.mkdir(exist_ok=True, parents=True)
if any(
    (out / f).exists()
    for f in (
        "timings.csv",
        "requests.csv",
        "cardinality.csv",
        "verification.json",
        "ablate.csv",
        "witness.csv",
    )
):
    raise FileExistsError("Specify a fresh directory with --out.")


def rows(path):
    with path.open("r", encoding="utf-8-sig", newline="") as fp:
        return list(csv.DictReader(fp))


def write(name, data):
    with (out / name).open("w", encoding="utf8", newline="") as fp:
        wr = csv.DictWriter(fp, fieldnames=list(data[0]), lineterminator="\n")
        wr.writeheader()
        wr.writerows(data)


def digest(f):
    with f.open("rb") as fp:
        return hashlib.file_digest(fp, "sha256").hexdigest()


cols = rows(ROOT / "data/columns.csv")
req = defaultdict(list)
for q in rows(ROOT / "data/queries.csv"):
    k = q["key"]
    req[k].append(q)
    assert int(q["row"]) == len(req[k])
assert len(cols) == 13 and sum(map(len, req.values())) == 5296


def verify(root):
    for f in ("ablate.csv", "witness.csv"):
        (out / f).write_bytes((root / "R9" / "results" / f).read_bytes())
    check = defaultdict(int)
    for c in cols:
        k = c["key"]
        q = req[k]
        tape = (root / "tapes" / (k + ".mix")).read_text(encoding="utf8").splitlines()
        truth = rows(root / "tapes" / (k + ".truth"))
        assert len(tape) == len(truth) == len(q)
        for raw, r, t in zip(tape, q, truth):
            g, i, v, d, f = raw.split()
            assert (g, i, v, d) == tuple(r[name] for name in ("group", "id", "q", "k"))
            assert float(f) == float(r["threshold"]) and int(r["short"]) == int(int(d) < 127)
            assert all(r[j] == t[j] for j in ("group", "id", "q", "k", "z"))
            assert int(t["hash"]) == int(r["hash_hex"], 16)
            check["query_tapes"] += 1
    stats = []
    detailed = []
    agr = []
    for cp, sdir, r in [("R8", "round8", 3), ("R9", "sql", 6)]:
        ar = root / cp
        runs = {(x["key"], x["method"], int(x["rep"])): x for x in rows(ar / "tables/runs.csv")}
        assert len(runs) == len(cols) * r * r
        for c in cols:
            k = c["key"]
            q = req[k]
            path = ar / "results" / sdir / k
            allQ = {}
            tm = rows(path / "time.csv")
            for a in tm:
                t = int(a["trial"])
                method = a["method"]
                raw = rows(path / f"{t}.{method}.csv")
                assert len(raw) == len(q)
                for j, (x, y) in enumerate(zip(raw, q)):
                    assert all(x[w] == y[w] for w in ["group", "id", "q", "k", "z"]) and int(
                        x["hash"]
                    ) == int(y["hash_hex"], 16)
                    if method in ["Patch", "Anchor", "Fast"]:
                        assert 0 <= int(x["probes"]) <= 4 * int(y["z"])
                    if t:
                        assert (x["w"], x["probes"]) == (
                            allQ[method, 0][j]["w"],
                            allQ[method, 0][j]["probes"],
                        )
                rec = runs[k, method, t]
                setup = int(a["ow"]) + int(a["bw"])
                lat = [int(x["wall"]) for x in raw]
                z = sum(int(x["z"]) for x in raw)
                sc = sum(w for w, x in zip(lat, raw) if int(x["k"]) < 127)
                calc = dict(
                    setup=setup,
                    query=sum(lat),
                    total=setup + sum(lat),
                    z=z,
                    p95=sorted(lat)[math.ceil(0.95 * len(q)) - 1],
                    rss=int(a["rss"]),
                )
                if cp == "R9":
                    calc.update(short=sc, long=sum(lat) - sc)
                if method not in ("V", "OT"):
                    calc.update(probes=sum(int(x["probes"]) for x in raw))
                assert all(int(rec[w]) == value for w, value in calc.items()), (
                    k,
                    method,
                    t,
                    calc,
                    rec,
                )
                check[cp + "_calls"] += len(q)
                check[cp + "_intervals"] += z
                allQ[method, t] = raw
                stats.append(
                    dict(
                        campaign=cp,
                        key=k,
                        method=method,
                        round=t,
                        setup=setup,
                        query=sum(lat),
                        short=sc,
                        long=sum(lat) - sc,
                        total=setup + sum(lat),
                        p95=calc["p95"],
                        peak_KiB=calc["rss"],
                        probes=calc.get("probes", ""),
                    )
                )
            if cp == "R8":
                for a, b in zip(allQ["Anchor", 0], allQ["Fast", 0]):
                    assert (a["probes"], a["w"]) == (b["probes"], b["w"])
                    check["builder_probe_matches"] += 1
            if cp == "R9":
                order = [tuple(x["method"] for x in tm if int(x["trial"]) == t) for t in range(r)]
                assert all(len(set(row)) == 6 for row in zip(*order))
                assert len(set(pair for row in order for pair in zip(row, row[1:]))) == 30
                for j, x in enumerate(q):
                    row = dict(key=k, row=j + 1, n=c["n"], q=x["q"], k=x["k"], z=x["z"])
                    for method in ("Fast", "Patch", "Tier", "OFold", "OT", "V"):
                        timings = [int(allQ[method, t][j]["wall"]) for t in range(r)]
                        row[method + "_ns"] = median(timings)
                        row[method + "_relFast"] = median(
                            timings[t] / int(allQ["Fast", t][j]["wall"]) for t in range(r)
                        )
                        if method not in ("V", "OT"):
                            row[method + "_probes"] = allQ[method, 0][j]["probes"]
                    row["switched"] = int(int(allQ["Patch", 0][j]["w"]) < 0)
                    work = int(allQ["OFold", 0][j]["w"])
                    row["OFold_scan"] = int(work < 0)
                    row["OFold_work"] = work
                    assert (work < 0) == (
                        int(x["k"]) < 256 and 3 * abs(work) >= (int(c["n"]) + 1023) // 1024
                    )
                    if work < 0:
                        assert int(row["OFold_probes"]) == (int(c["n"]) + 63) // 64
                    detailed.append(row)
        print("Raw timing records verified", dict(check), flush=True)
    write("timings.csv", stats)
    write("requests.csv", detailed)

    def hit_runs(X, t):
        # A separate run-based reference. Join consecutive runs again for k>1.
        n = len(X)
        st = []
        en = []
        num = 0
        less = 0
        jump = 1 << 20
        for low in range(0, n, jump):
            v = X[low : low + jump] <= t
            less += int(np.count_nonzero(X[low : low + jump] < t))
            num += int(v.sum())
            changes = np.flatnonzero(v[1:] != v[:-1]) + 1
            st.append(low + changes[v[changes]])
            en.append(low + changes[~v[changes]] - 1)
            if v[0]:
                st.append(np.array([low]))
            if v[-1]:
                en.append(np.array([low + len(v) - 1]))
        return np.sort(np.concatenate(st)), np.sort(np.concatenate(en)), num, less

    def sessions(a, b, k):
        if not len(a):
            return np.empty((0, 2), "int64")
        cuts = np.flatnonzero(a[1:] - b[:-1] > k)
        return np.column_stack((a[np.r_[0, cuts + 1]], b[np.r_[cuts, len(b) - 1]]))

    for name in ["ablate", "witness", "timings", "requests"]:
        assert (RESULTS / (name + ".csv")).read_text("utf-8-sig") == (
            out / (name + ".csv")
        ).read_text("utf-8-sig"), name
    assert check["R8_calls"] + check["R9_calls"] == 238320
    assert check["builder_probe_matches"] == check["query_tapes"] == 5296
    if args.logs_only:
        print("PASS: 238,320 calls and all campaign summaries match.")
        return
    for c in cols:
        k = c["key"]
        q = req[k]
        path = base / "columns" / (k + ".f8")
        assert digest(path) == c["sha256"], k
        X = np.memmap(path, mode="r", dtype="<f8")
        assert len(X) == int(c["n"])
        with (
            zipfile.ZipFile(RESULTS / "endpoints.zip") as archive,
            archive.open(k + ".csv") as fp,
        ):
            records = np.loadtxt(fp, delimiter=",", skiprows=1, dtype=np.int64, ndmin=2)
        assert records.shape == (int(c["intervals"]), 3)
        assert (np.diff(records[:, 0]) >= 0).all()
        offsets = np.r_[0, np.cumsum([int(x["z"]) for x in q])]
        grouped = defaultdict(list)
        for i, x in enumerate(q):
            grouped[float(x["threshold"])].append(i)
        for t, ids in grouped.items():
            a, b, f, less = hit_runs(X, t)
            for i in ids:
                x = q[i]
                ref = records[offsets[i] : offsets[i + 1]]
                rank = (len(X) - 1) * int(x["q"]) // 1000
                assert less <= rank < f, (k, i, less, rank, f)
                check["rank_matches"] += 1
                assert np.all(ref[:, 0] == i)
                ans = sessions(a, b, int(x["k"]))
                assert np.array_equal(ans, ref[:, 1:]), (k, i)
                agr.append(
                    dict(key=k, row=i + 1, n=len(X), threshold=t, k=x["k"], f=f, z=len(ans))
                )
                check["matches"] += 1
                check["ordered_intervals"] += len(ans)
        del X
        print(k, "OK", len(q), "requests,", len(records), "intervals", flush=True)
    assert check["ordered_intervals"] == 1732112 and check["matches"] == 5296
    write("cardinality.csv", sorted(agr, key=lambda x: (x["key"], x["row"])))
    (out / "verification.json").write_text(json.dumps(dict(check), indent=2), encoding="utf8")
    assert (RESULTS / "cardinality.csv").read_text("utf-8-sig") == (
        out / "cardinality.csv"
    ).read_text("utf-8-sig")
    print("PASS", dict(check))


with tempfile.TemporaryDirectory() as td:
    unpack("raw", Path(td))
    verify(Path(td))
