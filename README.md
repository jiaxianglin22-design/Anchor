# Anchor

**An output-sensitive index for threshold session queries**

Anchor finds the first and last qualifying positions of each episode in an ordered numeric column. A position is a hit when its value is at most the threshold. Two consecutive hits belong to the same session when their distance is at most the gap limit. Both parameters can change between queries.

For example, the hits `0, 3, 4, 7, 12, 13, 14` give four sessions at gap 2, two at gap 4, and one at gap 5. The [worked example](scripts/framework.py) reconstructs the index keys and checks all three answers.

### Try a query

On x86-64 Linux with AVX2, GCC, Python 3.11+ and the SQLite development files installed, run these commands from the repository root.

```sh
python scripts/build.py --target query
./build/query
```

The build checks 6,660 queries against a scan. The example prints inclusive, zero-based endpoints.

```text
left,right
0,0
3,4
7,7
12,14
```

To query a column of little-endian binary64 values, run `./build/query COLUMN.f8 THRESHOLD GAP Fast` or use `Patch`. Encode missing values as positive infinity and retain their positions.

### Check the published measurements

```sh
python -m pip install -r requirements.txt
python scripts/check.py
```

The check works offline after dependency installation. It replays the analysis of 238,320 timed query calls, reconstructs five tables, compares two independent timing series, and checks the chart data and grid case study. To recompute every reported interval directly from its input column, follow the [reproduction guide](REPRODUCE.md).

| Material | Contents |
| --- | --- |
| [src](src) | C++17 index, comparison methods, SQLite adapter and experiment drivers |
| [scripts](scripts) | Build, input preparation, experiment schedules, independent checks, tables and plots |
| [data](data) | Column registry, query definitions, prepared samples and source manifests |
| [results](results) | Timed passes, ordered endpoints, controlled studies and numerical summaries |

### What the index guarantees

Anchor searches jointly over the two block distances at which a boundary can remain uncertain. For logarithmic block width, the index takes linear time to build and uses a linear number of auxiliary bits. Reporting `z` sessions takes `O((z+1) log(2n))` time and at most `4z` probes of the source column. Each probe is a logical block visit, including revisits.

The implementation uses 64-position blocks. Over the 5,296 recorded queries, Fast made 2,503,246 probes and OFold made 15,512,860. See [the measurements](results/requests.csv) for per-query costs. Elapsed time, preprocessing, memory, and block visits are recorded separately.

### Citation and reuse

Jiaxiang Lin and Zhiyuan Fu. *Anchor: Joint Search over Block Distances for Output-Sensitive Threshold Session Queries*. This repository accompanies the manuscript. Use [CITATION.cff](CITATION.cff) to cite the software and record the commit you used.

The [MIT License](LICENSE) covers the original software. [Data sources and terms](DATASETS.md) lists attribution, transformations and separate reuse conditions. Supported by National Energy SO Open Data. Trade-derived research data are attributed to Binance Vision and licensed under [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/).
