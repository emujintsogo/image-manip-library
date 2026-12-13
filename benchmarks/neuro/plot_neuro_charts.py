"""Draw the neuroimaging benchmark's charts and slice comparison as PNGs.

usage: python benchmarks/neuro/plot_neuro_charts.py --timings TIMINGS.txt --data BASE --out DIR

TIMINGS.txt is bench_neuro's output for a scan. BASE is that scan's raw
slices from nifti_to_raw.py (BASE.u16 and BASE.txt); the error chart needs it.
The slice comparison uses the slice_*.png images that `bench_neuro --png DIR`
wrote. Needs numpy and matplotlib.

Written to DIR:
  chart_time_per_volume.png   time per volume, with and without the gamma step
  chart_time_breakdown.png    time per step: OpenCV's four calls vs our table
  chart_shortcut_error.png    error of OpenCV's 8-bit shortcut at each raw intensity
  slice_comparison.png        the saved axial slice: exact, 8-bit first, difference
"""

import argparse
import re
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib.patches import Patch  # noqa: E402
from matplotlib.ticker import MaxNLocator  # noqa: E402

# same colors as benchmarks/plot_benchmarks.py
OURS = "#2b6cb0"       # img::
OPENCV = "#dd6b20"     # OpenCV
REFERENCE = "#718096"  # hand-written loop
INEXACT = "#f6ad55"    # OpenCV's inexact 8-bit shortcut
ROUNDING = "#a0aec0"   # errors of 1 level
DPI = 160


# ---------- reading the benchmark output ----------

ROW = re.compile(r"^  (\S.*?)\s{2,}([\d.]+)ms\s+([\d.]+)ms")


def parse_timings(path):
    sections = {}
    current = None
    info = {}
    for line in Path(path).read_text().splitlines():
        if line.startswith("data:"):
            m = re.search(r"= ([\d.]+M) voxels; shift (\d+), window \[(\d+), (\d+)\], gamma ([\d.]+)", line)
            info.update(voxels=m.group(1), shift=int(m.group(2)), lo=int(m.group(3)),
                        hi=int(m.group(4)), gamma=float(m.group(5)))
        elif line.startswith("OpenCV ") and "threads" in line:
            m = re.match(r"OpenCV (\S+), threads: (\w+); (\d+) timed runs", line)
            info.update(opencv=m.group(1), threads=m.group(2), runs=int(m.group(3)))
        elif line and not line.startswith(" ") and not line.startswith(("each run", "errors vs")):
            current = line.split(",")[0].split(":")[0].strip()
            sections[current] = {}
        elif current is not None and (m := ROW.match(line)):
            sections[current][m.group(1).strip()] = float(m.group(2))
        elif "table alone" in line:
            info["table_ms"] = float(re.search(r"([\d.]+) ms", line).group(1))
        elif "OpenCV per call" in line:
            nums = [float(x) for x in re.findall(r"([\d.]+) ms", line)]
            info["per_call"] = dict(zip(["convertTo to float", "max (clamp at 0)", "pow (gamma)",
                                         "convertTo to 8-bit"], nums))
    gamma_sec = next(v for k, v in sections.items() if k.startswith("shift -> window -> gamma"))
    volume_sec = next(v for k, v in sections.items() if k.startswith("same pipeline"))
    control_sec = next(v for k, v in sections.items() if k.startswith("control"))
    return info, gamma_sec, volume_sec, control_sec


def shortcut_error(shift, lo, hi, gamma):
    """|exact - shortcut| for every 16-bit input, as the benchmark computes both."""
    def round_half_away(x):  # img::saturate_cast<std::uint8_t>(double)
        r = np.where(x >= 0, np.floor(x + 0.5), np.ceil(x - 0.5))
        return np.clip(r, 0, 255).astype(np.int64)

    v = np.arange(65536, dtype=np.float64)
    t = np.clip((np.minimum(v + shift, 65535.0) - lo) / (hi - lo), 0.0, 1.0)
    exact = round_half_away(255.0 * t ** gamma)
    # OpenCV: convertTo(CV_8U, 255 * alpha, 255 * beta) in float, rounding half to even, then cv::LUT
    a = np.float32(255.0 / (hi - lo))
    b = np.float32(255.0 * (shift - lo) / (hi - lo))
    u8 = np.clip(np.rint(v.astype(np.float32) * a + b), 0, 255).astype(np.int64)
    lut8 = round_half_away(255.0 * (np.arange(256) / 255.0) ** gamma)
    return np.abs(exact - lut8[u8])


# ---------- charts ----------

def add_bar_labels(ax, bars, fmt="{:.2f} ms"):
    for bar in bars:
        height = bar.get_height()
        ax.annotate(fmt.format(height), xy=(bar.get_x() + bar.get_width() / 2, height),
                    xytext=(0, 3), textcoords="offset points", ha="center", va="bottom", fontsize=8)


def finish_axis(ax, ylabel):
    ax.set_ylabel(ylabel)
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    ax.set_axisbelow(True)
    ax.margins(y=0.12)


def bar_panel(ax, items, title):
    bars = ax.bar([label for label, _, _ in items], [ms for _, ms, _ in items],
                  color=[color for _, _, color in items], width=0.55)
    add_bar_labels(ax, bars)
    ax.set_title(title)


def run_label(info):
    threads = "1 thread" if info["threads"] == "1" else f"{info['threads']} threads"
    return (f"T1 brain scan ({info['voxels']} voxels), median of {info['runs']} runs, "
            f"OpenCV {info['opencv']}, {threads}")


def chart_time_per_volume(info, gamma_sec, control_sec, out):
    with_gamma = [
        ("OpenCV\nexact (4 calls)", gamma_sec["OpenCV: 4 calls, float intermediates"], OPENCV),
        ("OpenCV\n8-bit first (inexact)", gamma_sec["OpenCV: 8-bit first, then cv::LUT (lossy)"], INEXACT),
        ("img::\n16-bit table", gamma_sec["ours: same op as a 16-bit table, s | Lookup"], OURS),
        ("Hand-written\nloop + table", gamma_sec["hand-written loop + table, uninitialized out"], REFERENCE),
    ]
    without_gamma = [
        ("OpenCV\n1 call", control_sec["OpenCV: 1 call"], OPENCV),
        ("img::\n16-bit table", control_sec["ours: same op as a 16-bit table, s | Lookup"], OURS),
    ]
    fig, axes = plt.subplots(1, 2, figsize=(10.5, 4.4), sharey=True,
                             gridspec_kw={"width_ratios": [2, 1]})
    bar_panel(axes[0], with_gamma, "Shift → window → gamma → 8-bit")
    finish_axis(axes[0], "Median time (ms, lower is better)")
    bar_panel(axes[1], without_gamma, "Without gamma")
    finish_axis(axes[1], "")
    fig.suptitle(run_label(info), y=1.02)
    return save(fig, out, "chart_time_per_volume.png")


def chart_time_breakdown(info, volume_sec, out):
    calls = info["per_call"]
    table_ms = info["table_ms"]
    lookup_ms = volume_sec["ours: volume | Lookup"] - table_ms
    steps = [
        ("convertTo\nto float", calls["convertTo to float"], OPENCV),
        ("max\n(clamp at 0)", calls["max (clamp at 0)"], OPENCV),
        ("pow\n(gamma)", calls["pow (gamma)"], OPENCV),
        ("convertTo\nto 8-bit", calls["convertTo to 8-bit"], OPENCV),
        ("Build\ntable", table_ms, OURS),
        ("Lookup\npass", lookup_ms, OURS),
    ]
    fig, ax = plt.subplots(figsize=(8.5, 4.4))
    bar_panel(ax, steps, "Time per step, whole volume")
    finish_axis(ax, "Median time (ms)")
    ax.legend(handles=[Patch(color=OPENCV, label="OpenCV exact route"),
                       Patch(color=OURS, label="img:: 16-bit table")])
    return save(fig, out, "chart_time_breakdown.png")


def chart_shortcut_error(info, data_base, out, x_max=100):
    head_min = int(Path(data_base + ".txt").read_text().split()[6])
    err = shortcut_error(info["shift"], info["lo"], info["hi"], info["gamma"])[: x_max + 1]
    fig, ax = plt.subplots(figsize=(8.5, 4.0))
    ax.bar(np.arange(x_max + 1), err, width=0.8,
           color=[OPENCV if e > 1 else ROUNDING for e in err])
    ax.axvline(head_min - 0.5, color=REFERENCE, linestyle="--", linewidth=1)
    ax.annotate(f"head (raw ≥ {head_min})", xy=(head_min + 1, 0.97), xycoords=("data", "axes fraction"),
                va="top", fontsize=8, color=REFERENCE)
    ax.set_title("OpenCV 8-bit shortcut: error vs the exact 16-bit result")
    ax.set_xlabel("Raw scanner intensity")
    ax.set_xlim(-1, x_max + 1)
    ax.yaxis.set_major_locator(MaxNLocator(integer=True))
    finish_axis(ax, "Error (gray levels)")
    ax.legend(handles=[Patch(color=OPENCV, label="off by more than 1"),
                       Patch(color=ROUNDING, label="off by 1 (rounding)")], loc="center right")
    return save(fig, out, "chart_shortcut_error.png")


def slice_comparison(out):
    panels = [("slice_exact.png", "img:: exact"),
              ("slice_8bit_first.png", "OpenCV 8-bit first"),
              ("slice_diff_x40.png", "Difference × 40")]
    paths = [out / name for name, _ in panels]
    if not all(p.exists() for p in paths):
        print("skipped slice_comparison.png: run bench_neuro with --png", out)
        return None
    images = [plt.imread(p) for p in paths]
    images = [im[..., 0] if im.ndim == 3 else im for im in images]
    height, width = images[0].shape
    fig, axes = plt.subplots(1, 3, figsize=(10.5, 3.5 * height / width + 0.4))
    for ax, image, (_, title) in zip(axes, images, panels):
        ax.imshow(image, cmap="gray", vmin=0.0, vmax=1.0, interpolation="nearest")
        ax.set_title(title)
        ax.axis("off")
    return save(fig, out, "slice_comparison.png")


def save(fig, out, name):
    path = out / name
    fig.tight_layout()
    fig.savefig(path, dpi=DPI, bbox_inches="tight")
    plt.close(fig)
    print("wrote", path)
    return path


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--timings", required=True)
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    info, gamma_sec, volume_sec, control_sec = parse_timings(args.timings)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    chart_time_per_volume(info, gamma_sec, control_sec, out)
    chart_time_breakdown(info, volume_sec, out)
    chart_shortcut_error(info, args.data, out)
    slice_comparison(out)


if __name__ == "__main__":
    main()
