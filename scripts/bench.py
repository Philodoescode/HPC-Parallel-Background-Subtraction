"""Benchmark sweep for the report: Seq vs OpenMP vs MPI over input sizes and
worker counts, median of REPS runs, with a byte-level parity check of every run
against the sequential output for the same input.

Two sweeps:
  resolution : 320x240, 640x480, 1280x960 at M=300, target 150, TH=40,
               OpenMP threads and MPI processes 1, 2, 4, 8, 16
  frames     : 640x480, M = 100, 300, 1000, 1700 (middle frame), 4 workers

Runs are interleaved (every configuration once, then repeat) so slow drift of
the machine spreads over all configurations instead of hitting one.

usage (from the repo root, after `make all`, with mpiexec on PATH):
  uv run --no-project -- python -I scripts/bench.py [reps]
writes output/bench/raw.csv and output/bench/summary.csv
"""

import csv
import filecmp
import re
import statistics
import subprocess
import sys
from pathlib import Path

REPS = int(sys.argv[1]) if len(sys.argv) > 1 else 5
TH = 40
WORKERS = [1, 2, 4, 8, 16]
SIZES = {"320x240": "datasets/highway", "640x480": "datasets/highway_640x480",
         "1280x960": "datasets/highway_1280x960"}
FRAME_SWEEP = ("640x480", [100, 300, 1000, 1700], 4)
OUT = Path("output/bench")


def exe(name):
    for p in (Path(f"bin/{name}.exe"), Path(f"bin/{name}")):
        if p.is_file():
            return str(p.resolve())
    raise SystemExit(f"bin/{name} not found; build it first with `make all`")


MAIN, MPI = exe("main"), exe("mpi")
LINE = re.compile(r"algo=([0-9.]+) io=([0-9.]+)")


def configs():
    for size, folder in SIZES.items():
        yield ("resolution", size, folder, 300, 150, "seq", 1)
        for w in WORKERS:
            yield ("resolution", size, folder, 300, 150, "omp", w)
            yield ("resolution", size, folder, 300, 150, "mpi", w)
    size, ms, w = FRAME_SWEEP
    for m in ms:
        for ver in ("seq", "omp", "mpi"):
            yield ("frames", size, SIZES[size], m, 0, ver, 1 if ver == "seq" else w)


def run(sweep, size, folder, m, target, ver, w):
    out = OUT / "img" / sweep / f"{size}_M{m}" / f"{ver}{w}"
    if ver == "seq":
        cmd = [MAIN, "seq", folder, str(m), str(target), str(TH), str(out)]
    elif ver == "omp":
        cmd = [MAIN, "omp", folder, str(m), str(target), str(TH), str(w), str(out)]
    else:
        cmd = ["mpiexec", "-n", str(w), MPI, folder, str(m), str(target), str(TH), str(out)]
    res = subprocess.run(cmd, capture_output=True, text=True, check=True)
    match = LINE.search(res.stdout)
    if not match:
        raise SystemExit(f"no timing line from {cmd}:\n{res.stdout}\n{res.stderr}")
    ref = OUT / "img" / sweep / f"{size}_M{m}" / "seq1"
    same = all(filecmp.cmp(ref / f, out / f, shallow=False)
               for f in ("Estimated_Background.png", "Foreground_Mask.png"))
    return float(match.group(1)), float(match.group(2)), same


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    cfgs = list(configs())
    rows = []
    for rep in range(1, REPS + 1):
        for c in cfgs:
            algo, io, same = run(*c)
            rows.append((*c, rep, algo, io, same))
            print(f"rep {rep} {c[0]:10} {c[1]:8} M={c[3]:<4} {c[5]}{c[6]:<2} "
                  f"algo={algo:.6f} io={io:.3f} {'match' if same else 'MISMATCH'}", flush=True)
    head = ["sweep", "size", "folder", "M", "target", "version", "workers"]
    with open(OUT / "raw.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(head + ["rep", "algo_s", "io_s", "matches_seq"])
        w.writerows(rows)
    with open(OUT / "summary.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(head + ["runs", "algo_median_s", "algo_min_s", "algo_max_s",
                           "io_median_s", "all_match"])
        for c in cfgs:
            mine = [r for r in rows if r[:7] == c]
            a = [r[8] for r in mine]
            w.writerow([*c, len(mine), statistics.median(a), min(a), max(a),
                        statistics.median(r[9] for r in mine), all(r[10] for r in mine)])
    bad = sum(not r[10] for r in rows)
    print(f"{len(rows)} runs, {bad} mismatches -> {OUT / 'summary.csv'}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
