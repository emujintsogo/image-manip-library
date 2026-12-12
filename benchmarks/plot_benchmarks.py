#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "matplotlib>=3.7",
# ]
# ///
"""Plot Google Benchmark JSON results from bench_image.

Usage:
    ./build/bench_image \\
        --benchmark_repetitions=5 \\
        --benchmark_report_aggregates_only=true \\
        --benchmark_min_warmup_time=0.2 \\
        --benchmark_out=results/benchmarks.json \\
        --benchmark_out_format=json

    python3 benchmarks/plot_benchmarks.py \\
        --input results/benchmarks.json \\
        --outdir results/plots

    # Or with uv (auto-installs matplotlib in an isolated environment):
    uv run benchmarks/plot_benchmarks.py \\
        --input results/benchmarks.json \\
        --outdir results/plots
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

TIME_UNIT_TO_MS = {
    "ns": 1e-6,
    "us": 1e-3,
    "ms": 1.0,
    "s": 1e3,
}


def canonical_run_name(run_name: str) -> str:
    """Strip Google Benchmark timing suffixes such as /real_time."""
    for suffix in ("/real_time", "/manual_time"):
        if run_name.endswith(suffix):
            return run_name[: -len(suffix)]
    return run_name


def load_benchmarks(json_path: Path) -> tuple[dict[str, Any], dict[str, dict[str, Any]]]:
    """Load Google Benchmark JSON, preferring median aggregates over raw runs."""
    data = json.loads(json_path.read_text(encoding="utf-8"))
    context = data.get("context", {})
    records: dict[str, dict[str, Any]] = {}

    for entry in data.get("benchmarks", []):
        run_type = entry.get("run_type", "iteration")
        if run_type == "iteration":
            key = canonical_run_name(entry["run_name"])
            records[key] = normalize_entry(entry, key)

    for entry in data.get("benchmarks", []):
        if entry.get("run_type") == "aggregate" and entry.get("aggregate_name") == "median":
            key = canonical_run_name(entry["run_name"])
            records[key] = normalize_entry(entry, key)

    return context, records


def normalize_entry(entry: dict[str, Any], name: str) -> dict[str, Any]:
    unit = entry.get("time_unit", "ms")
    scale = TIME_UNIT_TO_MS.get(unit, 1.0)
    real_ms = float(entry["real_time"]) * scale
    mpx_s = float(entry["items_per_second"]) / 1e6 if "items_per_second" in entry else None
    gb_s = float(entry["bytes_per_second"]) / 1e9 if "bytes_per_second" in entry else None
    return {
        "name": name,
        "real_ms": real_ms,
        "real_raw": float(entry["real_time"]),
        "unit": unit,
        "mpx_s": mpx_s,
        "gb_s": gb_s,
    }


def add_bar_labels(ax: Any, bars: Any, fmt: str = "{:.1f}") -> None:
    for bar in bars:
        height = bar.get_height()
        if height > 0:
            ax.annotate(
                fmt.format(height),
                xy=(bar.get_x() + bar.get_width() / 2.0, height),
                xytext=(0, 3),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=8,
            )


def plot_ops_vs_opencv(
    plt: Any,
    records: dict[str, dict[str, Any]],
    outdir: Path,
    res_tag: str,
    res_label: str,
    ops: list[tuple[str, str]],
    pixel_suffix: str,
    filename: str,
) -> bool:
    series_defs = [
        ("img:: (1T)", f"BM_Img_{{op}}_{pixel_suffix}/{res_tag}", "#2b6cb0"),
        ("OpenCV (1T)", f"BM_OpenCV_1T_{{op}}_{pixel_suffix}/{res_tag}", "#dd6b20"),
        ("OpenCV (MT)", f"BM_OpenCV_MT_{{op}}_{pixel_suffix}/{res_tag}", "#38a169"),
    ]

    active_series = []
    for label, pattern, color in series_defs:
        vals = [records.get(pattern.format(op=op_key)) for op_key, _ in ops]
        if any(v is not None for v in vals):
            active_series.append((label, vals, color))

    if not active_series:
        return False

    fig, ax = plt.subplots(figsize=(max(7.5, 1.35 * len(ops)), 4.6))
    x = list(range(len(ops)))
    width = 0.78 / len(active_series)

    for idx, (label, vals, color) in enumerate(active_series):
        offset = (idx - (len(active_series) - 1) / 2.0) * width
        positions = [pos + offset for pos in x]
        heights = [v["mpx_s"] if (v and v["mpx_s"] is not None) else 0.0 for v in vals]
        bars = ax.bar(positions, heights, width, label=label, color=color)
        add_bar_labels(ax, bars, "{:.0f}")

    ax.set_ylabel("Throughput (Mpx/s, higher is better)")
    ax.set_title(f"{pixel_suffix} Operations vs. OpenCV — {res_label}")
    ax.set_xticks(x)
    ax.set_xticklabels([display for _, display in ops])
    ax.margins(y=0.12)
    ax.legend()
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    fig.tight_layout()
    fig.savefig(outdir / filename, dpi=160)
    plt.close(fig)
    return True


def plot_fusion_and_polymorphism(
    plt: Any,
    records: dict[str, dict[str, Any]],
    outdir: Path,
    res_tag: str = "3840/2160",
    res_label: str = "4K (3840x2160)",
) -> bool:
    float_keys = [
        ("Fused\nPointOp", f"BM_Design_Fused_OverlayBright_RGB/{res_tag}", "#2b6cb0"),
        ("Unfused\n2 Passes", f"BM_Design_Unfused_OverlayBright_RGB/{res_tag}", "#dd6b20"),
        ("Virtual\nDispatch", f"BM_Design_Virtual_OverlayBright_RGB/{res_tag}", "#c53030"),
    ]
    int_keys = [
        ("Fused\nPointOp", f"BM_Design_MemBound_Fused_RGB/{res_tag}", "#2b6cb0"),
        ("Unfused\n3 Passes", f"BM_Design_MemBound_Unfused_RGB/{res_tag}", "#dd6b20"),
        ("Virtual\nDispatch", f"BM_Design_MemBound_Virtual_RGB/{res_tag}", "#c53030"),
    ]

    if not all(k in records for _, k, _ in float_keys + int_keys):
        return False

    fig, axes = plt.subplots(1, 2, figsize=(10.5, 4.4))
    panels = [
        (axes[0], "Compute-Bound Float Chain\n(Overlay | Brightness)", float_keys),
        (axes[1], "Memory-Bound Integer Chain\n(Invert | Xor | Invert)", int_keys),
    ]

    for ax, title, items in panels:
        labels = [lbl for lbl, _, _ in items]
        times = [records[key]["real_ms"] for _, key, _ in items]
        colors = [col for _, _, col in items]
        bars = ax.bar(labels, times, color=colors, width=0.55)
        add_bar_labels(ax, bars, "{:.2f} ms")
        ax.set_ylabel("Median Time (ms, lower is better)")
        ax.set_title(title)
        ax.margins(y=0.12)
        ax.grid(axis="y", linestyle="--", alpha=0.4)

    fig.suptitle(f"Loop Fusion vs. Eager Passes vs. Virtual Dispatch — {res_label}", y=1.02)
    fig.tight_layout()
    fig.savefig(outdir / "fusion_and_polymorphism.png", dpi=160, bbox_inches="tight")
    plt.close(fig)
    return True


def plot_view_and_zero_overhead(
    plt: Any,
    records: dict[str, dict[str, Any]],
    outdir: Path,
    res_tag: str = "3840/2160",
    res_label: str = "4K (3840x2160)",
) -> bool:
    view_pairs = [
        ("FlipH", f"BM_Design_FlipH_ViewThenRead_RGB/{res_tag}", f"BM_Design_FlipH_CopyThenRead_RGB/{res_tag}"),
        ("Rotate90CW", f"BM_Design_Rotate90CW_ViewThenRead_RGB/{res_tag}", f"BM_Design_Rotate90CW_CopyThenRead_RGB/{res_tag}"),
    ]
    gray_keys = (
        f"BM_Img_Grayscale_RGB/{res_tag}",
        f"BM_Design_Grayscale_RawPtr_RGB/{res_tag}",
    )

    has_views = all(vk in records and ck in records for _, vk, ck in view_pairs)
    has_gray = all(k in records for k in gray_keys)
    if not (has_views and has_gray):
        return False

    fig, axes = plt.subplots(1, 2, figsize=(10.5, 4.4))

    ax = axes[0]
    x = list(range(len(view_pairs)))
    width = 0.34
    view_ms = [records[vk]["real_ms"] for _, vk, _ in view_pairs]
    copy_ms = [records[ck]["real_ms"] for _, _, ck in view_pairs]
    b1 = ax.bar([pos - width / 2 for pos in x], view_ms, width, label="Strided ImageView + Read", color="#2b6cb0")
    b2 = ax.bar([pos + width / 2 for pos in x], copy_ms, width, label="Eager Copy + Read", color="#dd6b20")
    add_bar_labels(ax, b1, "{:.2f}")
    add_bar_labels(ax, b2, "{:.2f}")
    ax.set_xticks(x)
    ax.set_xticklabels([name for name, _, _ in view_pairs])
    ax.set_ylabel("Median Time (ms, lower is better)")
    ax.set_title("Zero-Copy View vs. Eager Copy + Read")
    ax.margins(y=0.12)
    ax.legend()
    ax.grid(axis="y", linestyle="--", alpha=0.4)

    ax = axes[1]
    g_labels = ["img::Grayscale\n(C++20 PointOp)", "Hand-written\nRaw uint8_t* Loop"]
    g_times = [records[gray_keys[0]]["real_ms"], records[gray_keys[1]]["real_ms"]]
    gbars = ax.bar(g_labels, g_times, color=["#2b6cb0", "#718096"], width=0.48)
    add_bar_labels(ax, gbars, "{:.2f} ms")
    ax.set_ylabel("Median Time (ms, lower is better)")
    ax.set_title("Zero-Overhead Abstraction Check")
    ax.margins(y=0.12)
    ax.grid(axis="y", linestyle="--", alpha=0.4)

    fig.suptitle(f"ImageView Tradeoffs & Zero-Overhead Check — {res_label}", y=1.02)
    fig.tight_layout()
    fig.savefig(outdir / "view_vs_copy_and_zero_overhead.png", dpi=160, bbox_inches="tight")
    plt.close(fig)
    return True


def print_markdown_summary(records: dict[str, dict[str, Any]]) -> None:
    print("| Benchmark | Median Time | Throughput (Mpx/s) |")
    print("|---|---:|---:|")
    for name, rec in records.items():
        time_str = f"{rec['real_raw']:.2f} {rec['unit']}"
        mpx_str = f"{rec['mpx_s']:.1f}" if rec["mpx_s"] is not None else "—"
        print(f"| `{name}` | {time_str} | {mpx_str} |")


def main() -> int:
    parser = argparse.ArgumentParser(description="Plot bench_image Google Benchmark JSON output.")
    parser.add_argument(
        "--input",
        type=Path,
        default=Path("results/benchmarks.json"),
        help="Path to Google Benchmark JSON file.",
    )
    parser.add_argument(
        "--outdir",
        type=Path,
        default=Path("results/plots"),
        help="Directory to save generated PNG charts.",
    )
    parser.add_argument(
        "--markdown-only",
        action="store_true",
        help="Print the Markdown summary table without requiring matplotlib or generating PNG charts.",
    )
    args = parser.parse_args()

    if not args.input.exists():
        raise SystemExit(f"Input file not found: {args.input}")

    context, records = load_benchmarks(args.input)

    rgb_ops = [
        ("FlipH", "FlipH"),
        ("FlipV", "FlipV"),
        ("Rotate90CW", "Rotate90"),
        ("Brightness", "Brightness"),
        ("Grayscale", "Grayscale"),
        ("Overlay", "Overlay"),
    ]
    g16_ops = [
        ("FlipH", "FlipH"),
        ("Rotate90CW", "Rotate90"),
        ("Brightness", "Brightness"),
    ]

    generated: list[str] = []
    if not args.markdown_only:
        try:
            import matplotlib

            matplotlib.use("Agg")
            import matplotlib.pyplot as plt
        except ModuleNotFoundError as exc:
            raise SystemExit(
                "matplotlib is required to generate PNG charts. "
                "Install it (`pip install matplotlib`), run via `uv run benchmarks/plot_benchmarks.py ...`, "
                "or pass `--markdown-only` for the Markdown table."
            ) from exc

        args.outdir.mkdir(parents=True, exist_ok=True)
        if plot_ops_vs_opencv(
            plt, records, args.outdir, "1920/1080", "1080p (1920x1080)", rgb_ops, "RGB", "ops_vs_opencv_rgb_1080p.png"
        ):
            generated.append("ops_vs_opencv_rgb_1080p.png")
        if plot_ops_vs_opencv(
            plt, records, args.outdir, "3840/2160", "4K (3840x2160)", rgb_ops, "RGB", "ops_vs_opencv_rgb_4k.png"
        ):
            generated.append("ops_vs_opencv_rgb_4k.png")
        if plot_ops_vs_opencv(
            plt, records, args.outdir, "3840/2160", "4K (3840x2160)", g16_ops, "Gray16", "ops_vs_opencv_gray16_4k.png"
        ):
            generated.append("ops_vs_opencv_gray16_4k.png")
        if plot_fusion_and_polymorphism(plt, records, args.outdir):
            generated.append("fusion_and_polymorphism.png")
        if plot_view_and_zero_overhead(plt, records, args.outdir):
            generated.append("view_vs_copy_and_zero_overhead.png")

    print(
        f"Host CPUs: {context.get('num_cpus', '?')} | Build: {context.get('build_mode', '?')} | OpenCV: {context.get('opencv', '?')}"
    )
    if generated:
        print(f"Generated {len(generated)} charts in {args.outdir}: {', '.join(generated)}\n")
    print_markdown_summary(records)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
