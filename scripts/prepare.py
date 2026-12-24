"""Restore archived inputs and optionally fetch the four externally hosted columns.

The default is offline. Use --fetch jena wave10 market10 or --fetch all.
Consult DATASETS.md before downloading, in particular for the two trade prefixes.
"""

import argparse
import csv
import hashlib
import http.client
import io
import lzma
import shutil
import tempfile
import urllib.request
import zipfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
YEAR_SHA = "708771cc2c5f060611c31a76b1c8288f466938114fb7571790c89f569e4a1722"
WAVE_URL = "https://gwosc.org/eventapi/json/GWTC-1-confident/GW150914/v3/H-H1_GWOSC_4KHZ_R1-1126257415-4096.hdf5"
WAVE_SHA = "8ef8b762cff53b422429c474b1e35a6d9bfa86f3ed0c0d3e855f599781390a27"
JENA_SHA = "63d757501e92284a7de7cdbef0337f03b24e13ead7ac2b5b8c86a18d8e38ba5b"
TRADES = "https://data.binance.vision/data/spot/daily/trades/BTCUSDT/"
EXTERNAL = ("jena", "wave10", "market10", "market100")


def rows(path):
    with path.open("r", encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))


REGISTRY = {r["key"]: r for r in rows(DATA / "columns.csv")}


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def validate(path, expected):
    if digest(path) != expected:
        raise ValueError(
            f"SHA-256 mismatch for {path}. Keep this file separate and check the source version."
        )


def save(path, sha, writer):
    """Write a new file only after checking its contents."""
    path.parent.mkdir(exist_ok=True, parents=True)
    if path.exists():
        validate(path, sha)
        return
    with tempfile.TemporaryDirectory(dir=path.parent) as td:
        tmp = Path(td) / path.name
        with tmp.open("xb") as out:
            writer(out)
        validate(tmp, sha)
        if path.exists():
            validate(path, sha)
        else:
            tmp.rename(path)


def download(url, path, sha):
    def transfer(out):
        print("Fetching", url, flush=True)
        with urllib.request.urlopen(url, timeout=90) as src:
            expected = src.headers.get("Content-Length")
            shutil.copyfileobj(src, out, 1 << 20)
            if expected is not None and out.tell() != int(expected):
                raise OSError(f"Incomplete download of {url}")

    # Downloads can stop early. Preserve earlier cache entries and retry only new files.
    for attempt in range(3):
        try:
            save(path, sha, transfer)
            return path
        except (OSError, http.client.HTTPException, ValueError) as exc:
            if path.exists() or attempt == 2:
                raise
            print(f"Retrying {path.name} after {exc}", flush=True)


def temperature(cache, out):
    z = download(REGISTRY["jena"]["source"], cache / "jena.zip", JENA_SHA)
    with zipfile.ZipFile(z) as archive, archive.open("jena_climate_2009_2016.csv") as raw:
        reader = csv.DictReader(io.TextIOWrapper(raw, encoding="latin1"))
        # The file has irregular steps. Row order defines the query positions.
        np.fromiter((float(row["T (degC)"]) for row in reader), dtype="<f8").tofile(out)


def strain(cache, out):
    import h5py

    path = download(WAVE_URL, cache / "h1.h5", WAVE_SHA)
    with h5py.File(path, "r") as dataset:
        s = dataset["strain/Strain"]
        if s.shape != (16777216,) or s.attrs["Xspacing"] != 1 / 4096:
            raise ValueError("Unexpected H1 strain layout")
        np.asarray(s[:10000000], dtype="<f8").tofile(out)


def market(cache, out, n):
    import pandas as pd

    left = n
    next_id = 2408185868
    for day in rows(DATA / "trades.csv"):
        name = "BTCUSDT-trades-" + day["date"]
        path = download(TRADES + name + ".zip", cache / (name + ".zip"), day["sha256"])
        count = 0
        stamp = -1
        with zipfile.ZipFile(path) as archive, archive.open(name + ".csv") as csvfile:
            # Avoid low-precision decimal conversion on the input prices.
            for chunk in pd.read_csv(
                csvfile,
                header=None,
                usecols=[0, 1, 4],
                dtype={0: "int64", 1: "float64", 4: "int64"},
                float_precision="round_trip",
                chunksize=250000,
            ):
                ids = chunk[0].to_numpy()
                values = chunk[1].to_numpy(dtype="<f8")
                times = chunk[4].to_numpy()
                if ids[0] != next_id or not np.all(np.diff(ids) == 1):
                    raise ValueError("Trade IDs are not consecutive")
                if (
                    times[0] < stamp
                    or np.any(np.diff(times) < 0)
                    or not (np.isfinite(values) & (values > 0)).all()
                ):
                    raise ValueError("Invalid trade record")
                amount = min(left, len(ids))
                values[:amount].tofile(out)
                count += len(ids)
                next_id += len(ids)
                stamp = int(times[-1])
                left -= amount
            if count != int(day["rows"]) or next_id - 1 != int(day["final_id"]):
                raise ValueError("Daily row count or last trade mismatch")
        if left == 0:
            return
    raise ValueError("Incomplete set of trades")


def read_cached(path, out, n):
    with path.open("rb") as f:
        for i in range(0, n, 1 << 19):
            out.write(f.read(8 * min(n - i, 1 << 19)))


def year(out):
    with lzma.open(DATA / "frequency.delta.xz") as f:
        last = 50000
        while buf := f.read(1 << 20):
            mhz = np.cumsum(np.frombuffer(buf, dtype="<i2"), dtype=np.int64) + last
            (mhz / 1000).astype("<f8").tofile(out)
            last = int(mhz[-1])


def prepare(work, cache, local, fetch):
    folder = work / "columns"
    save(work / "year.f8", YEAR_SHA, year)
    # Load the longer prefix first to avoid a second download or decode.
    keys = sorted(REGISTRY, key=lambda x: x == "market10")
    with zipfile.ZipFile(DATA / "samples.zip") as archive:
        for key in keys:
            r = REGISTRY[key]
            name = key + ".f8"
            path = folder / name
            n = int(r["n"])

            def make(out, key=key, name=name, n=n):
                if local and (local / name).is_file():
                    read_cached(local / name, out, n)
                elif key == "grid10":
                    read_cached(work / "year.f8", out, n)
                elif key == "jena":
                    temperature(cache, out)
                elif key == "wave10":
                    strain(cache, out)
                elif key == "market10" and (folder / "market100.f8").is_file():
                    read_cached(folder / "market100.f8", out, n)
                elif key.startswith("market"):
                    market(cache, out, n)
                else:
                    with archive.open(name) as f:
                        shutil.copyfileobj(f, out)

            if (
                key in EXTERNAL
                and key not in fetch
                and not path.exists()
                and not (local and (local / name).is_file())
                and not (key == "market10" and (folder / "market100.f8").is_file())
            ):
                continue
            save(path, r["sha256"], make)
            print("Verified", name, n, flush=True)
    with zipfile.ZipFile(ROOT / "results" / "raw.zip") as log:
        for k in REGISTRY:
            for ext in (".mix", ".truth"):
                name = k + ext
                raw = log.read("tapes/" + name)
                save(
                    work / "tapes" / name,
                    hashlib.sha256(raw).hexdigest(),
                    lambda out, raw=raw: out.write(raw),
                )
    missing = [k for k in REGISTRY if not (folder / (k + ".f8")).is_file()]
    print("Verified", 13 - len(missing), "of 13 columns and the full 2024 grid series.")
    if missing:
        print("External inputs available with --fetch:", *missing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, default=ROOT / "work")
    parser.add_argument("--cache", type=Path, default=ROOT / "cache")
    parser.add_argument(
        "--from-dir", type=Path, help="Directory of previously prepared .f8 columns"
    )
    parser.add_argument("--fetch", nargs="+", choices=(*EXTERNAL, "all"), default=[])
    args = parser.parse_args()
    fetch = set(EXTERNAL if "all" in args.fetch else args.fetch)
    prepare(args.work, args.cache, args.from_dir, fetch)


if __name__ == "__main__":
    main()
