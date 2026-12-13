"""Draw the proof-of-concept figures for the limitations and next-steps slides.

usage: python benchmarks/neuro/poc/plot_poc.py --dir benchmarks/neuro/results/poc

Reads fixes.txt (poc_fixes output) and volume.txt plus volume_*.png (poc_volume
output) from DIR, and writes there:
  chart_poc_fixes.png   brightness and vertical flip: today, the fix, a plain loop
  volume_views.png      axial, coronal and sagittal slices, square pixels vs true mm
  pipeline_example.png  photo -> fused point ops -> blur, with same-spot zoom-ins
                        (needs pipeline_example's three pipeline_*.png stages)
Needs numpy and matplotlib.
"""

import argparse
import re
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt  # noqa: E402

# same colors as benchmarks/neuro/plot_neuro_charts.py
OURS = "#2b6cb0"       # img:: with the fix
TODAY = "#90cdf4"      # img:: as it is today
REFERENCE = "#718096"  # plain loop over raw bytes
ACCENT = "#e53e3e"     # the one output pixel in the pipeline figure
DPI = 160

plt.rcParams.update({"font.size": 12, "axes.titlesize": 13})

ROW = re.compile(r"^  (\S.*?)\s{2,}([\d.]+)ms\s+([\d.]+)ms")


def parse_fixes(path):
    sections, current = {}, None
    for line in Path(path).read_text().splitlines():
        if line and not line.startswith(" ") and ":" not in line and "runs" not in line:
            current = line.strip()
            sections[current] = {}
        elif current and (m := ROW.match(line)):
            sections[current][m.group(1).strip()] = float(m.group(2))
    return sections


def bar_panel(ax, items, title):
    labels = [label for label, _, _ in items]
    values = [ms for _, ms, _ in items]
    bars = ax.bar(labels, values, color=[color for _, _, color in items], width=0.6)
    today = values[0]
    for bar, ms in zip(bars, values):
        text = f"{ms:.1f} ms" if ms >= 10 else f"{ms:.2f} ms"
        if ms < today * 0.8:
            text += f"\n{today / ms:.1f}× faster"
        ax.annotate(text, xy=(bar.get_x() + bar.get_width() / 2, ms), xytext=(0, 3),
                    textcoords="offset points", ha="center", va="bottom", fontsize=10)
    ax.set_title(title)
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    ax.set_axisbelow(True)
    ax.margins(y=0.25)
    ax.spines[["top", "right"]].set_visible(False)


def chart_fixes(out):
    s = parse_fixes(out / "fixes.txt")
    bright, flip_v = s["brightness"], s["flip vertical"]
    fig, axes = plt.subplots(1, 2, figsize=(7.6, 4.4))
    bar_panel(axes[0], [
        ("today", bright["today: img::Brightness (double math)"], TODAY),
        ("256-entry\ntable", bright["fix: 256-entry table, built every run"], OURS),
        ("plain\nloop", bright["floor: plain loop over raw bytes"], REFERENCE),
    ], "Brightness: fixed")
    bar_panel(axes[1], [
        ("today", flip_v["today: img::Flip (copy, then swap rows)"], TODAY),
        ("one\npass", flip_v["fix: one pass (copy rows in reverse)"], OURS),
        ("plain\nloop", flip_v["floor: plain loop over raw bytes"], REFERENCE),
    ], "Vertical flip: still open")
    for ax in axes:
        ax.set_ylabel("Median time (ms)")
    fig.suptitle("4K RGB image, median of 30 runs", fontsize=11, color="#4a5568")
    fig.tight_layout()
    return save(fig, out, "chart_poc_fixes.png")


def pipeline_figure(out, center=(330, 525), half=12, sigma_radius=9):
    """photo -> (Brightness | Grayscale) -> GaussianBlur, with same-spot zoom-ins."""
    names = ["pipeline_0_photo.png", "pipeline_1_points.png", "pipeline_2_filter.png"]
    if not all((out / n).exists() for n in names):
        print("skipped pipeline_example.png: run pipeline_example first")
        return None
    images = [plt.imread(out / n) for n in names]
    images = [im if im.ndim == 3 and im.shape[2] >= 3 else (im[..., 0] if im.ndim == 3 else im)
              for im in images]
    cx, cy = center
    crop = (slice(cy - half, cy + half + 1), slice(cx - half, cx + half + 1))

    fig = plt.figure(figsize=(12, 5.6))
    grid = fig.add_gridspec(2, 5, width_ratios=[1, 0.9, 1, 0.9, 1], height_ratios=[1.3, 1])
    fig.suptitle("auto out = photo | (Brightness{0.12F} | Grayscale{}) | GaussianBlur{Sigma{3.0}};",
                 family="monospace", fontsize=13)
    titles = ["photo", "after the point ops", "after the image filter"]
    for i, (image, title) in enumerate(zip(images, titles)):
        top = fig.add_subplot(grid[0, 2 * i])
        top.imshow(image, cmap="gray", vmin=0.0, vmax=1.0)
        top.add_patch(plt.Rectangle((cx - half, cy - half), 2 * half + 1, 2 * half + 1,
                                    fill=False, edgecolor=ACCENT, linewidth=1.5))
        top.set_title(title)
        top.axis("off")

        zoom = fig.add_subplot(grid[1, 2 * i])
        zoom.imshow(image[crop], cmap="gray", vmin=0.0, vmax=1.0, interpolation="nearest")
        zoom.add_patch(plt.Rectangle((half - 0.5, half - 0.5), 1, 1, fill=False,
                                     edgecolor=ACCENT, linewidth=2))
        if i == 1:  # what the blur reads for that one pixel
            r = sigma_radius
            zoom.add_patch(plt.Rectangle((half - r - 0.5, half - r - 0.5), 2 * r + 1, 2 * r + 1,
                                         fill=False, edgecolor=OURS, linewidth=2, linestyle="--"))
        zoom.set_xticks([])
        zoom.set_yticks([])
        zoom.set_xlabel("zoom: 25 x 25 pixels", fontsize=9, color="#4a5568")

    steps = [("Brightness | Grayscale", "PointOps, fused:\none pass, pixel by pixel",
              "1 pixel in\n→ 1 pixel out"),
             ("GaussianBlur", "ImageFilter:\nreads the neighbors",
              "19 x 19 pixels in\n→ 1 pixel out")]
    for j, (name, kind, zoom_text) in enumerate(steps):
        top = fig.add_subplot(grid[0, 2 * j + 1])
        top.axis("off")
        top.annotate("", xy=(0.95, 0.5), xytext=(0.05, 0.5), xycoords="axes fraction",
                     arrowprops=dict(arrowstyle="-|>", lw=2.5, color="#2d3748"))
        top.text(0.5, 0.62, name, ha="center", va="bottom", fontsize=12, weight="bold",
                 family="monospace", transform=top.transAxes)
        top.text(0.5, 0.38, kind, ha="center", va="top", fontsize=11, transform=top.transAxes)
        bottom = fig.add_subplot(grid[1, 2 * j + 1])
        bottom.axis("off")
        bottom.annotate("", xy=(0.95, 0.5), xytext=(0.05, 0.5), xycoords="axes fraction",
                        arrowprops=dict(arrowstyle="-|>", lw=1.5, color="#718096"))
        bottom.text(0.5, 0.42, zoom_text, ha="center", va="top", fontsize=11,
                    color=OURS if j else ACCENT, transform=bottom.transAxes)
    fig.tight_layout()
    return save(fig, out, "pipeline_example.png")


def volume_views(out):
    info = dict(line.split(" ", 1) for line in (out / "volume.txt").read_text().splitlines())
    sx, sy, sz = (float(v) for v in info["spacing_mm"].split())
    # (file, title, mm per pixel across, mm per pixel down)
    views = [("volume_axial.png", "axial", sx, sy),
             ("volume_coronal.png", "coronal", sx, sz),
             ("volume_sagittal.png", "sagittal", sy, sz)]
    fig, axes = plt.subplots(2, 3, figsize=(7.6, 5.6))
    for col, (name, title, across, down) in enumerate(views):
        image = plt.imread(out / name)
        image = image[..., 0] if image.ndim == 3 else image
        h, w = image.shape
        for row, extent in enumerate([(0, w, h, 0), (0, w * across, h * down, 0)]):
            ax = axes[row][col]
            ax.imshow(image, cmap="gray", vmin=0.0, vmax=1.0, extent=extent,
                      interpolation="nearest")
            ax.set_xticks([])
            ax.set_yticks([])
            ax.spines[:].set_visible(False)
        axes[0][col].set_title(title)
    axes[0][0].set_ylabel("1 voxel = 1 pixel\n(today)")
    axes[1][0].set_ylabel(f"voxel spacing\n{sx:g} × {sy:.2f} × {sz:.2f} mm")
    fig.tight_layout()
    return save(fig, out, "volume_views.png")


def save(fig, out, name):
    path = out / name
    fig.savefig(path, dpi=DPI, bbox_inches="tight", facecolor="white")
    plt.close(fig)
    print("wrote", path)
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dir", required=True, type=Path)
    args = parser.parse_args()
    chart_fixes(args.dir)
    volume_views(args.dir)
    pipeline_figure(args.dir)


if __name__ == "__main__":
    main()
