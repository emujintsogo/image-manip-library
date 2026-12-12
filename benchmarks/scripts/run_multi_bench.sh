#!/usr/bin/env bash
# Run an N-process x R-repetition randomized Google Benchmark campaign
# for bench_image with cooldowns, environment capture, and SHA-256 checksums.
#
# Usage:
#   ./benchmarks/scripts/run_multi_bench.sh [BENCH_BIN] [OUTDIR] [EXTRA_GBENCH_ARGS...]
#
# Environment overrides:
#   N_RUNS=10          Independent OS process invocations (default: 10)
#   REPS=10            In-process randomly interleaved repetitions (default: 10)
#   MIN_TIME=0.12s     Google Benchmark --benchmark_min_time (default: 0.12s)
#   MIN_WARMUP=0.1     Google Benchmark --benchmark_min_warmup_time (default: 0.1)
#   COOLDOWN_SEC=20    Cooldown between OS processes in seconds (default: 20)
#   MIN_RAW_ENTRIES=1  Minimum iteration entries expected per run (default: 1)
#   CXX                Compiler binary recorded in environment.json (default: c++)

set -euo pipefail

BENCH_BIN="${1:-./build-bench/bench_image}"
OUTDIR="${2:-results/multi-run-$(date -u +%Y-%m-%d)}"
if [[ $# -ge 2 ]]; then
  shift 2
elif [[ $# -eq 1 ]]; then
  shift 1
fi
USER_BENCH_ARGS=("$@")

N_RUNS="${N_RUNS:-10}"
REPS="${REPS:-10}"
MIN_TIME="${MIN_TIME:-0.12s}"
MIN_WARMUP="${MIN_WARMUP:-0.1}"
COOLDOWN_SEC="${COOLDOWN_SEC:-20}"
MIN_RAW_ENTRIES="${MIN_RAW_ENTRIES:-1}"
CXX_BIN="${CXX:-c++}"

GIT_SHA="${GIT_SHA:-$(git rev-parse HEAD 2>/dev/null || echo unknown)}"
GIT_BRANCH="${GIT_BRANCH:-$(git rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)}"
GIT_DIRTY="${GIT_DIRTY:-$(git status --porcelain 2>/dev/null | head -n 1 | wc -l | tr -d ' ')}"

mkdir -p "${OUTDIR}/raw"

if [[ ! -x "${BENCH_BIN}" ]]; then
  echo "ERROR: Benchmark binary not found or not executable: ${BENCH_BIN}" >&2
  exit 1
fi

get_load_1m() {
  uptime | awk -F'load averages?: ' '{print $2}' | awk '{gsub(",", "", $1); print $1}'
}

get_power_source() {
  if command -v pmset >/dev/null 2>&1; then
    pmset -g batt 2>/dev/null | head -n 1 | tr -d '\r' || echo "unknown"
  elif [[ -r /sys/class/power_supply/AC/online ]]; then
    if [[ "$(cat /sys/class/power_supply/AC/online)" == "1" ]]; then
      echo "AC Power"
    else
      echo "Battery"
    fi
  else
    echo "unknown"
  fi
}

echo "Capturing environment manifest to ${OUTDIR}/environment.json ..."
python3 - "${BENCH_BIN}" "${OUTDIR}" "${N_RUNS}" "${REPS}" "${MIN_TIME}" "${MIN_WARMUP}" "${COOLDOWN_SEC}" "${GIT_SHA}" "${GIT_BRANCH}" "${GIT_DIRTY}" "${CXX_BIN}" <<'PY'
import hashlib, json, os, platform, subprocess, sys
from datetime import datetime, timezone
from pathlib import Path

(
    bench_bin,
    outdir,
    n_runs,
    reps,
    min_time,
    min_warmup,
    cooldown,
    git_sha,
    git_branch,
    git_dirty,
    cxx_bin,
) = sys.argv[1:]

def run_out(cmd):
    try:
        return subprocess.check_output(cmd, text=True, stderr=subprocess.STDOUT).strip()
    except Exception as exc:
        return f"unavailable ({exc})"

def detect_cpu_brand():
    if sys.platform == "darwin":
        return run_out(["sysctl", "-n", "machdep.cpu.brand_string"])
    cpuinfo = Path("/proc/cpuinfo")
    if cpuinfo.exists():
        for line in cpuinfo.read_text(encoding="utf-8", errors="ignore").splitlines():
            if line.lower().startswith("model name"):
                return line.split(":", 1)[1].strip()
    return platform.processor() or "unknown"

def detect_mem_bytes():
    if sys.platform == "darwin":
        return run_out(["sysctl", "-n", "hw.memsize"])
    meminfo = Path("/proc/meminfo")
    if meminfo.exists():
        for line in meminfo.read_text(encoding="utf-8", errors="ignore").splitlines():
            if line.startswith("MemTotal:"):
                kb = int(line.split()[1])
                return str(kb * 1024)
    return "unknown"

def detect_os_release():
    if sys.platform == "darwin":
        return run_out(["sw_vers"])
    os_release = Path("/etc/os-release")
    if os_release.exists():
        return os_release.read_text(encoding="utf-8", errors="ignore").strip()
    return platform.version()

bin_sha256 = hashlib.sha256(Path(bench_bin).read_bytes()).hexdigest()
manifest = {
    "captured_utc": datetime.now(timezone.utc).isoformat(),
    "git_branch": git_branch,
    "git_sha": git_sha,
    "git_dirty": git_dirty != "0",
    "bench_binary": bench_bin,
    "bench_binary_sha256": bin_sha256,
    "protocol": {
        "n_process_runs": int(n_runs),
        "in_process_repetitions": int(reps),
        "total_samples_per_benchmark": int(n_runs) * int(reps),
        "random_interleaving": True,
        "report_aggregates_only": False,
        "min_time": min_time,
        "min_warmup_time": min_warmup,
        "cooldown_seconds": int(cooldown),
    },
    "host": {
        "platform": platform.platform(),
        "machine": platform.machine(),
        "os_release": detect_os_release(),
        "cpu_brand": detect_cpu_brand(),
        "ncpu": str(os.cpu_count() or "unknown"),
        "memsize_bytes": detect_mem_bytes(),
        "compiler_cxx": run_out([cxx_bin, "--version"]),
        "power_state": run_out(["pmset", "-g", "batt"]) if sys.platform == "darwin" else "unknown",
        "uptime_start": run_out(["uptime"]),
    },
}
(Path(outdir) / "environment.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
PY

LOG_CSV="${OUTDIR}/run_log.csv"
echo "run_id,utc_start,utc_end,elapsed_sec,exit_code,pre_load_1m,post_load_1m,raw_iteration_entries,power_source" > "${LOG_CSV}"

echo "Starting ${N_RUNS}-run multi-process campaign (${REPS} interleaved reps/run, min_time=${MIN_TIME}, warmup=${MIN_WARMUP}, cooldown=${COOLDOWN_SEC}s)"
echo "Output directory: ${OUTDIR}"

for i in $(seq 1 "${N_RUNS}"); do
  RUN_ID=$(printf "%02d" "${i}")
  OUT_JSON="${OUTDIR}/raw/run_${RUN_ID}.json"
  PRE_LOAD=$(get_load_1m)
  POWER_SRC=$(get_power_source)
  UTC_START=$(date -u +"%Y-%m-%dT%H:%M:%SZ")
  T0=$(date +%s)

  EXTRA_ARGS=()
  if [[ "${i}" -gt 1 ]]; then
    EXTRA_ARGS+=(--skip-verify)
  fi

  echo "[$(date +"%H:%M:%S")] === Run ${RUN_ID}/${N_RUNS} START (pre-load=${PRE_LOAD}) ==="
  set +e
  "${BENCH_BIN}" \
    ${EXTRA_ARGS[@]+"${EXTRA_ARGS[@]}"} \
    ${USER_BENCH_ARGS[@]+"${USER_BENCH_ARGS[@]}"} \
    --benchmark_repetitions="${REPS}" \
    --benchmark_enable_random_interleaving=true \
    --benchmark_min_warmup_time="${MIN_WARMUP}" \
    --benchmark_min_time="${MIN_TIME}" \
    --benchmark_report_aggregates_only=false \
    --benchmark_out="${OUT_JSON}" \
    --benchmark_out_format=json > "${OUTDIR}/raw/run_${RUN_ID}.stdout.log" 2>&1
  RC=$?
  set -e

  T1=$(date +%s)
  ELAPSED=$((T1 - T0))
  UTC_END=$(date -u +"%Y-%m-%dT%H:%M:%SZ")
  POST_LOAD=$(get_load_1m)

  RAW_COUNT=$(python3 - "${OUT_JSON}" <<'PY'
import json, sys
from pathlib import Path
p = Path(sys.argv[1])
if not p.exists():
    print(0)
else:
    data = json.loads(p.read_text(encoding="utf-8"))
    print(sum(1 for b in data.get("benchmarks", []) if b.get("run_type", "iteration") == "iteration"))
PY
)

  echo "${RUN_ID},${UTC_START},${UTC_END},${ELAPSED},${RC},${PRE_LOAD},${POST_LOAD},${RAW_COUNT},\"${POWER_SRC}\"" >> "${LOG_CSV}"
  echo "[$(date +"%H:%M:%S")] === Run ${RUN_ID}/${N_RUNS} DONE rc=${RC} elapsed=${ELAPSED}s raw_entries=${RAW_COUNT} post-load=${POST_LOAD} ==="

  if [[ "${RC}" -ne 0 ]] || [[ "${RAW_COUNT}" -lt "${MIN_RAW_ENTRIES}" ]]; then
    echo "ERROR: Run ${RUN_ID} failed (rc=${RC}, raw_entries=${RAW_COUNT}). Check ${OUTDIR}/raw/run_${RUN_ID}.stdout.log" >&2
    exit 1
  fi

  if [[ "${i}" -lt "${N_RUNS}" ]] && [[ "${COOLDOWN_SEC}" -gt 0 ]]; then
    echo "[$(date +"%H:%M:%S")] Cooling down ${COOLDOWN_SEC}s before next process..."
    sleep "${COOLDOWN_SEC}"
  fi
done

echo "Computing SHA-256 checksums..."
(
  cd "${OUTDIR}"
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 environment.json run_log.csv raw/run_*.json > SHA256SUMS.txt
  else
    sha256sum environment.json run_log.csv raw/run_*.json > SHA256SUMS.txt
  fi
)

echo "ALL ${N_RUNS} RUNS COMPLETE! Archive ready at ${OUTDIR}"
