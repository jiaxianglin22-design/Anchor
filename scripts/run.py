"""Run fresh measurements in a new directory. Existing results are read-only."""

import argparse
import csv
import ctypes
import io
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile
from pathlib import Path

from bundle import RESULTS, ROOT
from prepare import REGISTRY, rows, validate

KEYS = list(REGISTRY)
METHODS = ["Fast", "Patch", "Tier", "OFold", "V", "OT"]
SUPPLEMENT = ["proof", "space", "real", "sql", "runs", "frames"]
CAMPAIGNS = {
    "builders": ("R8/results/round8", 3, 728011),
    "sqlite": ("R9/results/sql", 6, 20261223),
}


def pin(core):
    if core is None:
        print("CPU affinity unchanged. Use --cpu for single-core timings.", flush=True)
        return
    if core < 0:
        raise ValueError("Choose a nonnegative CPU number")
    if os.name == "nt":
        kernel = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel.GetCurrentProcess.restype = ctypes.c_void_p
        handle = ctypes.c_void_p(kernel.GetCurrentProcess())
        if core >= 64 or not kernel.SetProcessAffinityMask(handle, ctypes.c_size_t(1 << core)):
            raise OSError("CPU is not available")
        mask = ctypes.c_size_t()
        capacity = ctypes.c_size_t()
        assert kernel.GetProcessAffinityMask(handle, ctypes.byref(mask), ctypes.byref(capacity))
        assert mask.value == 1 << core
    else:
        os.sched_setaffinity(0, {core})
        assert os.sched_getaffinity(0) == {core}


def order(mode, key, trial):
    j = KEYS.index(key)
    if mode == "builders":
        seq = ["Anchor", "Fast", "OFold"]
        if j % 2:
            seq.reverse()
        p = (j // 2 + trial) % 3
        return seq[p:] + seq[:p]
    return [METHODS[(v + trial + j) % 6] for v in (0, 1, 5, 2, 4, 3)]


def exe(cfg, name):
    return str((cfg.build / (name + (".exe" if os.name == "nt" else ""))).resolve(strict=True))


def append(path, *items):
    with path.open("a", encoding="ascii", newline="") as f:
        print(*items, sep=",", file=f)


def run_one(cfg, key, trial, scratch, archive):
    col = cfg.work / "columns" / (key + ".f8")
    tape = cfg.work / "tapes" / (key + ".mix")
    truth = rows(tape.with_suffix(".truth"))
    n = int(REGISTRY[key]["n"])
    folder = cfg.out / key
    if trial == 0:
        folder.mkdir()
        append(
            folder / "time.csv",
            "trial,pos,key,method,n,bc,bw,oc,ow,aux,rss,keys,copies,single,secondary",
        )
        append(folder / "load.csv", "trial,key,n,cpu,wall,bytes,rss,sqlite")

    def call(method):
        program = "benchmark"
        if cfg.mode == "builders":
            program = "fast" if method == "Fast" else "reference"
        path = folder / f"{trial}.{method}.csv"
        command = [
            exe(cfg, program),
            str(col),
            key,
            method,
            str(scratch),
            str(path),
            str(n),
            str(len(truth) if method != "INIT" else 0),
        ]
        environment = os.environ.copy()
        environment.pop("ANCHOR_ENDPOINTS", None)
        if cfg.endpoints and trial == 0 and method == "Fast":
            environment["ANCHOR_ENDPOINTS"] = str(folder / "ordered.csv")
        return subprocess.check_output(command, text=True, env=environment).strip()

    append(folder / "load.csv", trial, call("INIT"))
    shutil.copyfile(tape, scratch.with_suffix(".q"))
    for pos, method in enumerate(order(cfg.mode, key, trial)):
        start = time.monotonic()
        append(folder / "time.csv", trial, pos, call(method))
        path = folder / f"{trial}.{method}.csv"
        measured = rows(path)
        prefix = CAMPAIGNS[cfg.mode][0]
        saved = csv.DictReader(
            io.StringIO(archive.read(f"{prefix}/{key}/{path.name}").decode("ascii"))
        )
        for i, (x, y, z) in enumerate(zip(measured, truth, saved, strict=True)):
            assert all(x[c] == y[c] for c in ("group", "id", "q", "k", "z", "hash")), (
                key,
                i,
                method,
            )
            assert x["probes"] == z["probes"] and x["w"] == z["w"], (key, i, method)
            if method in {"Fast", "Patch", "Anchor"}:
                assert 0 <= int(x["probes"]) <= 4 * int(x["z"])
        if cfg.endpoints and trial == 0 and method == "Fast":
            with zipfile.ZipFile(RESULTS / "endpoints.zip") as zf:
                ref = zf.read(key + ".csv").decode("ascii").splitlines()[1:]
            assert ref == (folder / "ordered.csv").read_text("ascii").splitlines()
        print(
            f"{key} round {trial} {method} {len(truth)} queries checked in {time.monotonic() - start:.2f} s",
            flush=True,
        )


def campaign(cfg):
    _, rounds, seed = CAMPAIGNS[cfg.mode]
    rounds = cfg.rounds or rounds
    with zipfile.ZipFile(RESULTS / "raw.zip") as logs:
        for trial in range(rounds):
            permutation = KEYS.copy()
            random.Random(seed + trial).shuffle(permutation)
            for key in permutation:
                if key not in cfg.keys:
                    continue
                with tempfile.TemporaryDirectory(dir=cfg.out) as tmp:
                    run_one(cfg, key, trial, Path(tmp) / "pass", logs)
    print(
        "PASS:",
        rounds
        * sum(int(REGISTRY[k]["queries"]) for k in cfg.keys)
        * (3 if cfg.mode == "builders" else 6),
        "query executions",
    )


def supplement(cfg):
    for mode in SUPPLEMENT:
        driver = mode if mode in ("runs", "frames") else "measure"
        path = cfg.out / (mode + ".csv")
        print("Running", mode, flush=True)
        subprocess.run([exe(cfg, driver), str(cfg.work / "columns"), mode, str(path)], check=True)
    cmd = [
        sys.executable,
        str(ROOT / "scripts" / "compare_repeat.py"),
        str(cfg.out),
        "--report",
        str(cfg.out / "comparison.json"),
    ]
    if cfg.same_build:
        cmd.append("--same-build")
    subprocess.run(cmd, check=True)


def ablations(cfg):
    path = cfg.out / "ablate.csv"
    with path.open("xb") as out:
        subprocess.run([exe(cfg, "ablate"), *cfg.keys], check=True, cwd=cfg.work, stdout=out)
    ref = {(x["key"], x["band"], x["run"], x["mode"]): x for x in rows(RESULTS / "ablate.csv")}
    obs = rows(path)
    assert len(obs) == 64 * len(cfg.keys)
    for x in obs:
        y = ref[x["key"], x["band"], x["run"], x["mode"]]
        assert all(x[f] == y[f] for f in ["z", "probes", "dense", "token"])
    print("PASS:", len(obs), "ablation records")


def witness(cfg):
    path = cfg.out / "witness.csv"
    append(path, "blocks,method,k,n,z,reads,cap")
    with tempfile.TemporaryDirectory(dir=cfg.out) as td:
        p = Path(td)
        for m in (1, 4, 5, 64, 1024):
            n = 64 * m
            (p / "in").write_bytes(struct.pack("<dd", 0, 1) * (n // 2))
            (p / "db.q").write_text("Z 1 500 2 0\n", encoding="ascii")
            for method in ["INIT"] + METHODS:
                cmd = [
                    exe(cfg, "benchmark"),
                    str(p / "in"),
                    "periodic",
                    method,
                    str(p / "db"),
                    str(p / "log"),
                    str(n),
                    str(int(method != "INIT")),
                ]
                subprocess.run(
                    cmd,
                    env={**os.environ, "ANCHOR_ENDPOINTS": str(p / "ans")},
                    check=True,
                    stdout=subprocess.DEVNULL,
                )
                if method == "INIT":
                    continue
                row = rows(p / "log")[0]
                num = int(row["probes"])
                assert int(row["z"]) == 1 and (p / "ans").read_text("ascii") == f"0,0,{n - 2}\n"
                if method in ["Patch", "Fast"]:
                    assert num <= 4
                if method == "Tier":
                    assert num == m
                append(path, m, method, 2, n, 1, num if method not in ["V", "OT"] else "", 4)
    assert rows(path) == rows(RESULTS / path.name)
    print("PASS: 30 periodic tests")


def main():
    if not __debug__:
        raise RuntimeError("Run with assertions enabled.")
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("mode", choices=[*CAMPAIGNS, "supplement", "ablate", "witness"])
    cli.add_argument("--work", type=Path, default=ROOT / "work")
    cli.add_argument("--build", type=Path, default=ROOT / "build")
    cli.add_argument("--out", type=Path, help="New output folder. Defaults to work/new/MODE.")
    cli.add_argument("--cpu", type=int, help="Logical CPU for all child processes")
    cli.add_argument(
        "--keys",
        choices=KEYS,
        nargs="+",
        help="Columns to evaluate in a campaign or ablation run",
    )
    cli.add_argument("--rounds", type=int, help="Stop a campaign after this many complete rounds")
    cli.add_argument(
        "--endpoints",
        action="store_true",
        help="Save and check every Fast endpoint in the first round",
    )
    cli.add_argument(
        "--same-build", action="store_true", help="Check byte counts during the supplementary run"
    )
    cfg = cli.parse_args()
    if cfg.mode not in CAMPAIGNS and (cfg.endpoints or cfg.rounds is not None):
        cli.error("Choose sqlite or builders to use --endpoints or --rounds")
    if cfg.rounds is not None and not 1 <= cfg.rounds <= CAMPAIGNS[cfg.mode][1]:
        cli.error("Round count outside the recorded schedule")
    if cfg.same_build and cfg.mode != "supplement":
        cli.error("Use --same-build with supplement")
    if cfg.keys and cfg.mode in ["supplement", "witness"]:
        cli.error("This study has a fixed set of inputs")
    cfg.work = cfg.work.resolve()
    cfg.out = (cfg.out or cfg.work / "new" / cfg.mode).resolve()
    if cfg.mode == "supplement":
        cfg.keys = ["grid10", "wave10", "market10"]
    elif cfg.mode == "witness":
        cfg.keys = []
    else:
        cfg.keys = [k for k in KEYS if not cfg.keys or k in cfg.keys]
    for key in cfg.keys:
        col = cfg.work / "columns" / (key + ".f8")
        if not col.is_file():
            cli.error(f"Missing {key}. Run prepare.py first or restrict the keys.")
        validate(col, REGISTRY[key]["sha256"])
    pin(cfg.cpu)
    cfg.out.mkdir(parents=True, exist_ok=False)
    if cfg.mode in CAMPAIGNS:
        campaign(cfg)
    elif cfg.mode == "ablate":
        ablations(cfg)
    elif cfg.mode == "witness":
        witness(cfg)
    else:
        supplement(cfg)


if __name__ == "__main__":
    main()
