"""Reproduce the neuroimaging benchmark: data, build, timings, and charts.

usage: python benchmarks/neuro/reproduce.py [--runs N] [--build-dir DIR] [--out DIR]

1. Downloads the scan if it isn't there, and stops if it isn't the exact file the
   published numbers came from. The converted slices are checked the same way.
2. Builds bench_neuro in Release.
3. Runs it N times (default 10), each in a new process. bench_neuro itself stops the
   script if a result that should be exact isn't.
4. Writes to the output folder:
     runs/run_01.txt ...  the output of each run
     timings.txt          the same table, with the median over the runs for every number
     spread.txt           lowest, median, and highest time of each variant over the runs
     environment.txt      machine, compiler, library versions, and git commit
     *.png                the charts and the slice comparison
5. Does the same for the proofs of concept, in a poc folder next to it, and checks
   that reading the scan in C++ gives the same window and slice as Python and
   bench_neuro did.

Needs CMake, a C++20 compiler, OpenCV, zlib, and the packages in requirements.txt.
"""

import argparse
import hashlib
import importlib.metadata
import os
import platform
import re
import statistics
import subprocess
import sys
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
SCAN = HERE / "data" / "sub-01_T1w.nii.gz"
BASE = HERE / "data" / "sub-01_T1w"  # .u16 and .txt, from nifti_to_raw.py
URL = "https://s3.amazonaws.com/openneuro.org/ds000001/sub-01/anat/sub-01_T1w.nii.gz"

SHA256 = {
    ".nii.gz": "bdb7022ae229c5b8edd16425928c9243c562f84082b9b8e6f97cdba8b9354a98",
    ".u16": "df8533d92fdb1d65b6883dd5ecfc3075898ac5f5008f678b09bb508fe47788e5",
    ".txt": "ebde6df9a24e86b046db5e29d1f04664c05e791dc567d6d11d1923d0d9f22f44",
}

NUMBER = re.compile(r"\d+(?:\.\d+)?")
TIMED_ROW = re.compile(r"^  (\S.*?)\s{2,}([\d.]+)ms\s")


def run(*command):
    """Runs a command in the repo, and returns what it printed."""
    done = subprocess.run([str(c) for c in command], cwd=REPO, stdout=subprocess.PIPE, text=True)
    if done.returncode != 0:
        sys.exit(f"{done.stdout}\nfailed ({done.returncode}): {' '.join(map(str, command))}")
    return done.stdout


def check_sha256(path, suffix):
    actual = hashlib.sha256(path.read_bytes()).hexdigest()
    if actual != SHA256[suffix]:
        sys.exit(f"{path} is not the file the published numbers came from\n"
                 f"  expected sha256 {SHA256[suffix]}\n  got             {actual}\n"
                 "Delete it and run this again to get a fresh copy.")


def prepare_data():
    if not SCAN.exists():
        SCAN.parent.mkdir(parents=True, exist_ok=True)
        print("downloading", URL)
        partial = SCAN.with_suffix(".part")
        urllib.request.urlretrieve(URL, partial)
        partial.rename(SCAN)
    check_sha256(SCAN, ".nii.gz")
    run(sys.executable, HERE / "nifti_to_raw.py", SCAN, BASE)
    for suffix in (".u16", ".txt"):
        check_sha256(Path(f"{BASE}{suffix}"), suffix)
    print("data: scan and converted slices match their checksums")


def build(build_dir):
    run("cmake", "-S", REPO, "-B", build_dir, "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_TESTING=OFF",
        "-DIMAGE_MANIP_BUILD_BENCHMARKS=ON")
    run("cmake", "--build", build_dir, "--parallel", "--target", "bench_neuro", "poc_fixes",
        "poc_volume", "pipeline_example")
    print("built in", build_dir)


def environment(build_dir):
    cache = dict(re.findall(r"^(\w+):\w+=(.*)$", (build_dir / "CMakeCache.txt").read_text(), re.M))
    if platform.system() == "Darwin":
        cpu = run("sysctl", "-n", "machdep.cpu.brand_string").strip()
    else:
        info = Path("/proc/cpuinfo")
        names = re.findall(r"model name\s*: (.*)", info.read_text()) if info.exists() else []
        cpu = names[0] if names else platform.processor()
    changes = run("git", "status", "--porcelain").strip()
    packages = ", ".join(f"{p} {importlib.metadata.version(p)}"
                         for p in ("numpy", "nibabel", "matplotlib"))
    return "\n".join([
        f"date      {datetime.now(timezone.utc):%Y-%m-%d %H:%M} UTC",
        f"commit    {run('git', 'rev-parse', 'HEAD').strip()}"
        + (" + uncommitted changes" if changes else ""),
        f"system    {platform.platform()}, {cpu}, {os.cpu_count()} CPUs",
        f"compiler  {run(cache['CMAKE_CXX_COMPILER'], '--version').splitlines()[0]}",
        f"flags     {cache['CMAKE_CXX_FLAGS_RELEASE']} {cache['CMAKE_CXX_FLAGS']}".rstrip(),
        f"python    {platform.python_version()}; {packages}",
    ]) + "\n"


def combine(texts):
    """One run's text, with each number replaced by its median over all the runs."""
    combined = []
    for lines in zip(*(t.splitlines() for t in texts), strict=True):
        if len({NUMBER.sub("", re.sub(" +", " ", line)) for line in lines}) != 1:
            sys.exit("the runs printed different tables:\n" + "\n".join(lines))
        medians = iter([statistics.median(map(float, column))
                        for column in zip(*(NUMBER.findall(line) for line in lines))])

        def median_like(match):
            """The median, with as many decimals and characters as the number it replaces."""
            old = match.group()
            decimals = len(old.partition(".")[2])
            return f"{next(medians):{len(old)}.{decimals}f}"

        same = len(set(lines)) == 1
        combined.append(lines[0] if same else NUMBER.sub(median_like, lines[0]))
    return "\n".join(combined) + "\n"


def spread(texts):
    """Lowest, median, and highest time of each variant over the runs."""
    rows = []
    title = ""
    for lines in zip(*(t.splitlines() for t in texts), strict=True):
        matches = [TIMED_ROW.match(line) for line in lines]
        if all(matches):
            times = [float(m.group(2)) for m in matches]
            rows.append(f"  {matches[0].group(1):<44} {min(times):8.2f} "
                        f"{statistics.median(times):8.2f} {max(times):8.2f}")
        elif lines[0].startswith("  variant"):
            rows.append(f"\n{title}")
        title = lines[0]
    header = f"  {'variant':<44} {'lowest':>8} {'median':>8} {'highest':>8}"
    return (f"time in ms of each variant over {len(texts)} processes "
            f"(each one's own median)\n{header}\n" + "\n".join(rows) + "\n")


def run_many(count, out, *command):
    """Runs a command in separate processes, and saves what each printed and the medians."""
    (out / "runs").mkdir(parents=True, exist_ok=True)
    for old in (out / "runs").glob("run_*.txt"):
        old.unlink()
    texts = []
    for i in range(1, count + 1):
        print(f"{Path(command[0]).name}: run {i} of {count}", flush=True)
        texts.append(run(*command))
        (out / "runs" / f"run_{i:02}.txt").write_text(texts[-1])
    (out / "spread.txt").write_text(spread(texts))
    return combine(texts)


def check_volume(poc, bench_slice):
    """The C++ proof of concept has to agree with the Python converter and bench_neuro."""
    info = dict(line.split(" ", 1) for line in (poc / "volume.txt").read_text().splitlines())
    cpp = [int(n) for n in re.findall(r"\d+", info["auto_window"])]
    python = [int(n) for n in Path(f"{BASE}.txt").read_text().split()[3:]]
    if cpp != python:
        sys.exit(f"the automatic window differs: C++ {cpp}, Python {python}")
    if (poc / "volume_axial.png").read_bytes() != bench_slice.read_bytes():
        sys.exit(f"{poc / 'volume_axial.png'} differs from {bench_slice}")
    print("poc_volume: same window as Python, same slice as bench_neuro")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--runs", type=int, default=10, help="separate processes (default 10)")
    parser.add_argument("--build-dir", type=Path, default=REPO / "build-bench")
    parser.add_argument("--out", type=Path, default=HERE / "results" / "sub-01")
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be at least 1")
    build_dir, out = args.build_dir.resolve(), args.out.resolve()

    prepare_data()
    build(build_dir)

    timings = run_many(args.runs, out, build_dir / "bench_neuro", "--data", BASE, "--png", out)
    (out / "timings.txt").write_text(timings)
    (out / "environment.txt").write_text(environment(build_dir))
    run(sys.executable, HERE / "plot_neuro_charts.py", "--timings", out / "timings.txt",
        "--data", BASE, "--out", out)

    poc = out.parent / "poc"
    (poc / "fixes.txt").write_text(run_many(args.runs, poc, build_dir / "poc_fixes"))
    run(build_dir / "pipeline_example", REPO / "assets" / "test-image.jpg", poc)
    run(build_dir / "poc_volume", SCAN, poc)
    check_volume(poc, out / "slice_exact.png")
    run(sys.executable, HERE / "poc" / "plot_poc.py", "--dir", poc)
    run(sys.executable, HERE / "poc" / "plot_library_table.py", "--out", poc)

    for path in (out / "environment.txt", out / "spread.txt", poc / "spread.txt"):
        print(f"\n{path.read_text()}")
    print("results in", out, "and", poc)


if __name__ == "__main__":
    main()
