# Reproducing the Anchor experiments

Run commands from the repository root. Python 3.11–3.13 with assertions enabled is recommended. The software was verified with Python 3.13.7. A C++ build is only necessary for fresh queries and measurements.

## 1. Verify the archived results offline

```sh
python -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python scripts/check.py
```

On Windows, activate with `.venv\Scripts\Activate.ps1` in PowerShell. The checks use a temporary directory and leave the recorded measurements intact. They verify the file manifest when present, the 5,296 request definitions, the 238,320 recorded calls in two campaigns, the per-query probe counts, the supplementary repeat, the five tables, the charts, the 2024 monthly durations and the worked example. The final line should read `PASS`.

```sh
python scripts/evidence.py
python scripts/plots.py
python scripts/framework.py
python scripts/finite.py
python scripts/lower.py
```

The first two scripts write numerical summaries and LaTeX table bodies to `work/tables` and nine plots to `work/figures` and `work/artwork`. Installed fonts can change text metrics. The separate framework illustration is checked by `framework.py` using its 16 readings and four-position blocks. The C++ query program uses 64-position blocks, so its endpoints agree while its probe count can differ.

Compare the last two scripts' outputs to [upper.csv](results/upper.csv) and [lower.txt](results/lower.txt). The finite model checks 885,744 queries. Of the 7,057 queries with multiple cuts in a middle piece, 6,931 involve an uncertain edge and 126 only a certain edge. [pieces_check.py](scripts/pieces_check.py) counts both categories independently.

## 2. Restore inputs and recompute all endpoints

```sh
python scripts/prepare.py
```

This restores the eight sample columns, the annual grid series, the ten-million-row grid prefix, and all query tapes. The default is offline. Review [the data sources and reuse conditions](DATASETS.md) before selecting external files. To restore all thirteen workloads and check the points directly, run

```sh
python scripts/prepare.py --fetch all
python scripts/verify.py
```

The source files go in `cache`. The prepared columns go in `work/columns`. Allow several GB for downloads, columns and temporary files. Specifying `--fetch jena wave10 market10` omits the largest prefix. Pass `--from-dir PATH` to read previously prepared `KEY.f8` files from a local directory. Every prepared column must match [columns.csv](data/columns.csv). Existing mismatches are never overwritten.

The verification script checks each threshold rank by counting entries below and at the threshold. It independently extracts contiguous runs, joins them for each gap, and checks all 1,732,112 ordered endpoint pairs against [endpoints.zip](results/endpoints.zip). Results go to `work/verified`. Give `--out NEW_DIRECTORY` to repeat the check. Use `--logs-only` to omit the source-column pass.

## 3. Build and test the C++ implementation

Use an x86-64 processor with AVX2, GCC with C++17 and libstdc++, SQLite with virtual tables, and Zstandard development headers. On Debian or Ubuntu, the relevant packages are `g++`, `libsqlite3-dev` and `libzstd-dev`. Keep assertions enabled.

```sh
python scripts/build.py --jobs 2
./build/query --test
./build/query work/columns/air.f8 18 63 Patch
python scripts/run.py witness
python scripts/run.py sqlite --keys air --rounds 1 --endpoints
```

The last command checks 3,360 queries in a single six-method round. A fresh process runs each method. The test validates the result count, digest, logical probes and work counter. The extra endpoint export writes the first Fast pass and compares each interval. Omit `--endpoints` when measuring time.

For MinGW-w64, place the toolchain and the SQLite and Zstandard DLL directories on PATH. Use `python scripts/build.py -I PATH_TO_HEADERS --sqlite PATH_TO_SQLITE_DLL --zstd PATH_TO_ZSTD_DLL` and the `.exe` suffix when invoking binaries directly. The build uses `-O3 -march=native` and Windows stack alignment flags. The programs explicitly initialize SQLite. Windows reports process CPU as 0 and peak RSS as −1 in the Linux campaign format. Use Linux for comparable process statistics.

## 4. Run new experiments

Use a new directory for each command. Replace logical CPU 6 with one available to the process. Keep the benchmark host idle and run the studies one at a time for timing comparisons. The Linux process limit is 4 GiB per method. The largest study also needs temporary space for SQLite files.

```sh
python scripts/run.py builders --cpu 6 --out work/pass-builders
python scripts/run.py sqlite --cpu 6 --out work/pass-sqlite
python scripts/run.py ablate --cpu 6 --out work/pass-ablate
python scripts/run.py supplement --cpu 6 --out work/pass-extra
python scripts/grid_check.py work build/grid work/pass-grid
```

| Study | Protocol | What to compare |
| --- | --- | --- |
| builders | Three rounds of Anchor, Fast and OFold with rotation and reversal. Fast is compiled separately. | Build and open costs, equal Anchor and Fast probes. |
| sqlite | Six balanced orders of Fast, Patch, Tier, OFold, V and OT. The column order is shuffled with a fixed seed per round. | Setup, retrieval time per pass and maximum probes per session. |
| ablate | Four paths, two gap regimes and eight orders. | Masking, subtree skipping and switching to a scan. |
| supplement | Two-session inputs, retained payload, gap sweeps, position indexing, runs and compressed frames. | 31,068 rows, with a separate timing comparison in `comparison.json`. |
| grid | Annual grid data, both directions and 13 gaps. | 52 full endpoint sequences against direct scans and independent NumPy counts. |

Add `--same-build` to the supplementary run to compare retained bytes and compressed sizes on a matching toolchain. [compare_repeat.py](scripts/compare_repeat.py) can check an existing six-file measurement directory. Clock values vary across systems. Keep new timings separate from the reported ones.

The archived main measurements used Linux, AMD EPYC 9V74, GCC 14.2 and SQLite 3.46.1. The controlled studies used Windows 11, Intel Core i9-14900HX, 16 GiB RAM, GCC 16.2, SQLite 3.50.4 and Zstandard 1.5.7. They used one warmup pass on resident columns. Linux setup, resident queries, logical probes and physical frame decodes describe different costs.

## 5. Read the evidence

[queries.csv](data/queries.csv) fixes the workload independently of the machine. The one-based row within a key maps to the zero-based request index in the endpoint files. For percentile code `q`, the threshold is the value at zero-based sorted position `floor((n−1)q/1000)`. All ties qualify. Sessions use inclusive endpoints. Query gaps count column positions.

[raw.zip](results/raw.zip) contains the R8 builder comparison, the R9 six-method campaign and grid logs, and the tapes. The identifiers R8 and R9 are retained in the CSV summaries. Fields `bc,bw` and `oc,ow` are build and open times in CPU and elapsed nanoseconds. The per-request `wall` field measures retrieval in nanoseconds. The main timing summary uses complete passes. Negative work counters denote a path switch. Uninstrumented paths do not supply comparable source probes.

[repeat.zip](results/repeat.zip) is the separate supplementary repeat. [derived.zip](results/derived.zip) contains the reference tables and chart data used by the checks. [requests.csv](results/requests.csv) and [cardinality.csv](results/cardinality.csv) join on `key,row,n,k,z`. Probe counts are logical source visits with repeats. Measurements for V and OT are used for retrieval time only.
