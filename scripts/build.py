"""Build the query tool and experiment drivers with GCC, SQLite and Zstandard."""

import argparse
import os
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TARGETS = {
    "query": ("query.cpp", []),
    "benchmark": ("benchmark.cpp", []),
    "reference": ("benchmark.cpp", ["-DREFERENCE_BUILDER"]),
    "fast": ("benchmark.cpp", ["-DFAST_ONLY"]),
    "ablate": ("ablate.cpp", []),
    "measure": ("measure.cpp", []),
    "runs": ("runs.cpp", []),
    "grid": ("grid.cpp", []),
    "frames": ("frames.cpp", []),
}


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--target", choices=[*TARGETS, "all"], default="all")
    cli.add_argument("--out", type=Path, default=ROOT / "build")
    cli.add_argument("--cxx", default=os.environ.get("CXX", "g++"))
    cli.add_argument("-I", "--include", type=Path, action="append", default=[])
    cli.add_argument("--sqlite", default="-lsqlite3", help="SQLite linker flag or DLL path")
    cli.add_argument("--zstd", default="-lzstd", help="Zstandard linker flag or DLL path")
    cli.add_argument("--jobs", type=int, default=1)
    cli.add_argument("--ubsan", action="store_true")
    a = cli.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    flags = ["-std=c++17", "-O3", "-march=native"]
    if os.name == "nt":
        flags.extend(["-mprefer-vector-width=128", "-mstackrealign"])
    if a.ubsan:
        flags.extend(["-O1", "-g1", "-fsanitize=undefined", "-fno-sanitize-recover=all"])
    for f in a.include:
        flags.append("-I" + str(f.resolve()))

    def compile_one(name):
        code, defines = TARGETS[name]
        binary = a.out / (name + (".exe" if os.name == "nt" else ""))
        deps = [a.sqlite] + ([a.zstd] if name == "frames" else [])
        cmd = [a.cxx, *flags, *defines, str(ROOT / "src" / code), *deps, "-o", str(binary)]
        print("Building", name, flush=True)
        subprocess.run(cmd, check=True)
        if name == "query":
            subprocess.run([str(binary.resolve()), "--test"], check=True)

    tasks = TARGETS if a.target == "all" else [a.target]
    with ThreadPoolExecutor(max_workers=a.jobs) as pool:
        list(pool.map(compile_one, tasks))
    print("Built", len(tasks), "targets in", a.out)


if __name__ == "__main__":
    main()
