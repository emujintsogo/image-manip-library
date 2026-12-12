# Benchmark Suite & Reproducibility Guide

This directory contains the 3-tier Google Benchmark suite for `img::` and the multi-process statistical harness used to produce reproducible, confidence-interval-backed performance results.

## Suite Structure

The `bench_image` target runs four complementary groups of measurements at `1024x1024` and 4K (`3840x2160`) across `RGB`, `Gray16`, and `Rgb32f`:

- **Tier 1 — Zero-Overhead Abstraction Check (`bench_design.cpp`):** Compares `img::` directly against raw `uint8_t*` single-threaded scalar C++ loops to isolate C++20 concept, `Pixel`, and `operator|` cost.
- **Tier 2 — Portable Peers & Zero-Copy Views (`bench_external.cpp`, `bench_design.cpp`):** Compares `img::` against portable single-threaded C++ libraries (Boost.GIL and CImg) and measures `img::ImageView` creation and traversal against eager copy-and-read and Boost.GIL views.
- **Tier 3 — Hardware / SIMD / Threading Ceiling (`bench_ops_vs_opencv.cpp`):** Compares `img::` against single-threaded OpenCV (hand-tuned SIMD / NEON / KleidiCV) and multi-threaded OpenCV (TBB).
- **Loop Fusion vs. Eager vs. Virtual Dispatch (`bench_design.cpp`, `virtual_baseline.cpp`):** Compares compile-time `FusedPointOp` pipelines against unfused eager passes, Boost.GIL, and an out-of-line OOP virtual-dispatch baseline.

Before timing begins, `bench_main.cpp` verifies pixel-by-pixel equivalence across every implementation and prints compiler, CPU, and OpenCV HAL / SIMD / thread-count metadata.

## Prerequisites

- CMake 3.20 or later and a C++20 compiler
- Optional comparison peers auto-detected at configure time:
  - OpenCV (`core`, `imgproc`)
  - Boost headers (`Boost.GIL`)
  - CImg (`CImg.h`, or pass `-DIMAGE_MANIP_FETCH_CIMG=ON` to fetch pinned `v.4.1.1`)
- Python 3.10+ for analysis (`uv run` automatically installs `matplotlib>=3.7` via PEP 723 script metadata)

## Build in Release Mode

Always build benchmarks in `Release` mode (`-O3 -DNDEBUG`) with sanitizers and unit tests disabled:

```bash
cmake -S . -B build-bench \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF \
  -DIMAGE_MANIP_BUILD_BENCHMARKS=ON \
  -DIMAGE_MANIP_FETCH_CIMG=ON

cmake --build build-bench --parallel --target bench_image
```

Verify pixel equivalence across all enabled backends without running timed benchmarks:

```bash
./build-bench/bench_image --benchmark_filter='^$'
```

## Quick Single-Run Benchmark

For fast local iteration during development:

```bash
./build-bench/bench_image \
  --benchmark_repetitions=5 \
  --benchmark_enable_random_interleaving=true \
  --benchmark_report_aggregates_only=true \
  --benchmark_min_warmup_time=0.2 \
  --benchmark_out=results/benchmarks.json \
  --benchmark_out_format=json

uv run benchmarks/plot_benchmarks.py \
  --input results/benchmarks.json \
  --outdir results/plots
```

## Statistically Reproducible Multi-Run Protocol (10×10)

Single-process runs are vulnerable to ASLR memory-layout variance, run-order cache effects, and thermal throttling. For reported numbers, use the multi-process runner and analysis pipeline in `benchmarks/scripts/`.

### Host Conditions

- Plug laptops into AC power and disable Low Power Mode.
- Close browsers, video calls, indexing jobs, and other heavy background tasks.
- Keep compiler flags and hardware fixed across runs.

### 1. Execute the Multi-Process Campaign

```bash
./benchmarks/scripts/run_multi_bench.sh \
  ./build-bench/bench_image \
  results/multi-run-$(date -u +%Y-%m-%d)
```

Defaults (overridable via environment variables):

- `N_RUNS=10` independent OS process invocations (mitigates ASLR and allocator layout bias)
- `REPS=10` randomly interleaved Google Benchmark repetitions per process (`--benchmark_enable_random_interleaving=true --benchmark_report_aggregates_only=false`), yielding 100 timed samples per benchmark
- `MIN_TIME=0.12s` and `MIN_WARMUP=0.1`
- `COOLDOWN_SEC=20` between process launches to limit thermal drift
- Run 1 executes the full pixel-equivalence verification gate; Runs 2..N pass `--skip-verify`

Extra Google Benchmark flags can be passed after the output directory, for example a fast filtered smoke test:

```bash
N_RUNS=2 REPS=3 COOLDOWN_SEC=0 \
  ./benchmarks/scripts/run_multi_bench.sh \
  ./build-bench/bench_image \
  results/smoke \
  --benchmark_filter='BM_Img_Grayscale_RGB/3840/2160'
```

The runner writes:

- `environment.json` — git branch, commit SHA, binary SHA-256, compiler version, OS, CPU, RAM, power state, and protocol parameters
- `run_log.csv` — per-process UTC timestamps, elapsed seconds, exit code, pre/post 1-minute load averages, raw sample count, and power source
- `raw/run_01.json` .. `raw/run_NN.json` — raw Google Benchmark JSON outputs
- `SHA256SUMS.txt` — SHA-256 checksums covering `environment.json`, `run_log.csv`, and every `raw/run_*.json`

### 2. Compute Statistics and 95% CI Plots

```bash
uv run benchmarks/scripts/analyze_multi_run.py \
  --dir results/multi-run-$(date -u +%Y-%m-%d)
```

Pass `--no-plots` to skip PNG generation when only CSVs and `report.md` are needed.

Statistical definitions implemented in `analyze_multi_run.py`:

- **Primary estimator:** Mean and 95% Student-$t$ confidence interval across the `N` independent per-run medians (treating each OS process as an independent block).
- **Ratio confidence intervals:** 10,000-resample paired bootstrap 95% CI (fixed seed `20261211`) across per-run medians for Tier 1 overheads, view speedups, and fusion speedups.
- **Thermal stationarity audit:** Late/early ratio (second half of runs divided by first half) and Spearman rank correlation $\rho$ against run index, plus `plots/stability_drift_4k.png`.
- **Outliers:** Tukey $1.5 \times \text{IQR}$ outlier runs are annotated in `summary_stats.csv` and `report.md` and are never silently discarded.

## Output Directory Layout

By default, `run_multi_bench.sh` writes all outputs into a gitignored `results/` directory (for example, `results/multi-run-YYYY-MM-DD/`), keeping machine-specific benchmark data out of version control while letting anyone reproduce the full suite locally:

- `environment.json` — git SHA, binary SHA-256, compiler, OS, CPU, RAM, and protocol settings
- `run_log.csv` — per-process timings, exit codes, load averages, and power source
- `raw/run_01.json` .. `raw/run_NN.json` — raw Google Benchmark JSON files
- `SHA256SUMS.txt` — SHA-256 checksums for the raw campaign artifacts
- `samples.csv`, `summary_stats.csv`, `report.md`, and `plots/*.png` — generated by `analyze_multi_run.py`
