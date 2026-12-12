#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "matplotlib>=3.7",
# ]
# ///
"""Plot Google Benchmark JSON results from bench_image across 3 comparison tiers.

Usage:
    ./build-bench/bench_image \\
        --benchmark_repetitions=5 \\
        --benchmark_report_aggregates_only=true \\
        --benchmark_min_warmup_time=0.2 \\
        --benchmark_out=results/benchmarks.json \\
        --benchmark_out_format=json

    python3 benchmarks/plot_benchmarks.py \\
        --input results/benchmarks.json \\
        --markdown-only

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


def canonical_run_name(name: str) -> str:
    return name.removesuffix("/real_time")


def load_benchmarks(json_path: Path) -> tuple[dict[str, Any], dict[str, dict[str, Any]]]:
    """Load Google Benchmark JSON, preferring median aggregates over raw runs."""
    data = json.loads(json_path.read_text(encoding="utf-8"))
    context = data.get("context", {})
    records: dict[str, dict[str, Any]] = {}

    for entry in data.get("benchmarks", []):
        if entry.get("run_type", "iteration") == "iteration":
            key = canonical_run_name(entry["run_name"])
            records[key] = normalize_entry(entry, key)

    for entry in data.get("benchmarks", []):
        if entry.get("run_type") == "aggregate" and entry.get("aggregate_name") == "median":
            key = canonical_run_name(entry["run_name"])
            records[key] = normalize_entry(entry, key)

    for entry in data.get("benchmarks", []):
        if entry.get("run_type") == "aggregate" and entry.get("aggregate_name") == "cv":
            key = canonical_run_name(entry["run_name"])
            if key in records:
                records[key]["cv_pct"] = float(entry["real_time"]) * 100.0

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
        "cv_pct": None,
    }


def add_bar_labels(ax: Any, bars: Any, fmt: str = "{:.1f}", fontsize: int = 8) -> None:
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
                fontsize=fontsize,
            )


def plot_tier1_zero_overhead(
    plt: Any,
    records: dict[str, dict[str, Any]],
    outdir: Path,
    res_tag: str = "3840/2160",
    res_label: str = "4K (3840x2160)",
) -> bool:
    ops = [
        ("FlipH", "FlipH"),
        ("FlipV", "FlipV"),
        ("Rotate90CW", "Rotate90"),
        ("Brightness", "Brightness"),
        ("Grayscale", "Grayscale"),
        ("Overlay", "Overlay"),
    ]
    present = [
        (op_key, display)
        for op_key, display in ops
        if f"BM_Img_{op_key}_RGB/{res_tag}" in records
        and f"BM_Design_{op_key}_RawPtr_RGB/{res_tag}" in records
    ]
    if not present:
        return False

    fig, ax = plt.subplots(figsize=(max(8.5, 1.45 * len(present)), 4.8))
    x = list(range(len(present)))
    width = 0.36

    img_times = [records[f"BM_Img_{k}_RGB/{res_tag}"]["real_ms"] for k, _ in present]
    raw_times = [records[f"BM_Design_{k}_RawPtr_RGB/{res_tag}"]["real_ms"] for k, _ in present]

    b1 = ax.bar([i - width / 2 for i in x], img_times, width, label="img:: (C++20 API)", color="#2b6cb0")
    b2 = ax.bar([i + width / 2 for i in x], raw_times, width, label="Raw uint8_t* Scalar Loop", color="#718096")
    add_bar_labels(ax, b1, "{:.2f}")
    add_bar_labels(ax, b2, "{:.2f}")

    for idx, (img_t, raw_t) in enumerate(zip(img_times, raw_times)):
        if raw_t > 0:
            ratio = img_t / raw_t
            top = max(img_t, raw_t)
            ax.annotate(
                f"{ratio:.2f}x",
                xy=(idx, top),
                xytext=(0, 15),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=8,
                color="#2d3748",
                fontweight="bold",
            )

    ax.set_ylabel("Median Time (ms, lower is better)")
    ax.set_title(f"Tier 1: Abstraction Overhead — img:: vs. Raw Scalar C++ ({res_label})")
    ax.set_xticks(x)
    ax.set_xticklabels([display for _, display in present])
    ax.margins(y=0.22)
    ax.legend()
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    fig.tight_layout()
    fig.savefig(outdir / "tier1_zero_overhead_rgb_4k.png", dpi=160)
    plt.close(fig)
    return True


def plot_tier2_portable_peers(
    plt: Any,
    records: dict[str, dict[str, Any]],
    outdir: Path,
    res_tag: str = "3840/2160",
    res_label: str = "4K (3840x2160)",
) -> bool:
    ops = [
        ("FlipH", "FlipH"),
        ("FlipV", "FlipV"),
        ("Rotate90CW", "Rotate90"),
        ("Brightness", "Brightness"),
        ("Grayscale", "Grayscale"),
        ("Overlay", "Overlay"),
    ]
    series_defs = [
        ("img:: (1T, interleaved)", f"BM_Img_{{op}}_RGB/{res_tag}", "#2b6cb0"),
        ("Boost.GIL (1T, interleaved)", f"BM_BoostGIL_{{op}}_RGB/{res_tag}", "#805ad5"),
        ("CImg (1T, planar)", f"BM_CImg_{{op}}_RGB/{res_tag}", "#319795"),
    ]

    active_series = []
    for label, pattern, color in series_defs:
        vals = [records.get(pattern.format(op=op_key)) for op_key, _ in ops]
        if any(v is not None for v in vals):
            active_series.append((label, vals, color))

    if len(active_series) < 2:
        return False

    fig, ax = plt.subplots(figsize=(max(9.0, 1.55 * len(ops)), 4.8))
    x = list(range(len(ops)))
    width = 0.78 / len(active_series)

    for idx, (label, vals, color) in enumerate(active_series):
        offset = (idx - (len(active_series) - 1) / 2.0) * width
        positions = [pos + offset for pos in x]
        heights = [v["mpx_s"] if (v and v["mpx_s"] is not None) else 0.0 for v in vals]
        bars = ax.bar(positions, heights, width, label=label, color=color)
        add_bar_labels(ax, bars, "{:.0f}")

    ax.set_ylabel("Throughput (Mpx/s, higher is better)")
    ax.set_title(f"Tier 2: Portable Single-Threaded C++ Peers — {res_label}")
    ax.set_xticks(x)
    ax.set_xticklabels([display for _, display in ops])
    ax.margins(y=0.16)
    ax.legend()
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    fig.tight_layout()
    fig.savefig(outdir / "tier2_portable_peers_rgb_4k.png", dpi=160)
    plt.close(fig)
    return True


def plot_tier2_views_vs_boost_gil(
    plt: Any,
    records: dict[str, dict[str, Any]],
    outdir: Path,
    res_tag: str = "3840/2160",
    res_label: str = "4K (3840x2160)",
) -> bool:
    pairs = [
        (
            "FlipH",
            f"BM_Design_FlipH_ViewThenRead_RGB/{res_tag}",
            f"BM_BoostGIL_FlipH_ViewThenRead_RGB/{res_tag}",
            f"BM_Design_FlipH_CopyThenRead_RGB/{res_tag}",
        ),
        (
            "Rotate90CW",
            f"BM_Design_Rotate90CW_ViewThenRead_RGB/{res_tag}",
            f"BM_BoostGIL_Rotate90CW_ViewThenRead_RGB/{res_tag}",
            f"BM_Design_Rotate90CW_CopyThenRead_RGB/{res_tag}",
        ),
    ]
    if not all(a in records and b in records and c in records for _, a, b, c in pairs):
        return False

    fig, ax = plt.subplots(figsize=(7.8, 4.5))
    x = list(range(len(pairs)))
    width = 0.25

    img_v = [records[a]["real_ms"] for _, a, _, _ in pairs]
    gil_v = [records[b]["real_ms"] for _, _, b, _ in pairs]
    cpy_v = [records[c]["real_ms"] for _, _, _, c in pairs]

    b1 = ax.bar([i - width for i in x], img_v, width, label="img::ImageView + Read", color="#2b6cb0")
    b2 = ax.bar(x, gil_v, width, label="Boost.GIL View + Read", color="#805ad5")
    b3 = ax.bar([i + width for i in x], cpy_v, width, label="img:: Eager Copy + Read", color="#dd6b20")
    add_bar_labels(ax, b1, "{:.2f}")
    add_bar_labels(ax, b2, "{:.2f}")
    add_bar_labels(ax, b3, "{:.2f}")

    ax.set_ylabel("Median Time (ms, lower is better)")
    ax.set_title(f"Tier 2: Zero-Copy View Traversal — img::ImageView vs. Boost.GIL ({res_label})")
    ax.set_xticks(x)
    ax.set_xticklabels([name for name, _, _, _ in pairs])
    ax.margins(y=0.16)
    ax.legend()
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    fig.tight_layout()
    fig.savefig(outdir / "tier2_views_vs_boost_gil_4k.png", dpi=160)
    plt.close(fig)
    return True


def plot_tier3_opencv_ceiling(
    plt: Any,
    records: dict[str, dict[str, Any]],
    outdir: Path,
    res_tag: str,
    res_label: str,
    ops: list[tuple[str, str]],
    pixel_suffix: str,
    filename: str,
) -> bool:
    img_vals = [records.get(f"BM_Img_{op}_{pixel_suffix}/{res_tag}") for op, _ in ops]
    cv1_vals = [records.get(f"BM_OpenCV_1T_{op}_{pixel_suffix}/{res_tag}") for op, _ in ops]
    cvmt_vals = [records.get(f"BM_OpenCV_MT_{op}_{pixel_suffix}/{res_tag}") for op, _ in ops]

    if not any(img_vals) or not any(cv1_vals):
        return False

    has_mt = any(cvmt_vals)
    if has_mt:
        fig, axes = plt.subplots(1, 2, figsize=(max(11.0, 2.0 * len(ops)), 4.8))
        ax_1t, ax_mt = axes[0], axes[1]
    else:
        fig, ax_1t = plt.subplots(figsize=(max(7.5, 1.35 * len(ops)), 4.6))
        ax_mt = None

    x = list(range(len(ops)))
    labels = [display for _, display in ops]

    w1 = 0.36
    h_img = [v["mpx_s"] if (v and v["mpx_s"] is not None) else 0.0 for v in img_vals]
    h_cv1 = [v["mpx_s"] if (v and v["mpx_s"] is not None) else 0.0 for v in cv1_vals]
    b1 = ax_1t.bar([i - w1 / 2 for i in x], h_img, w1, label="img:: (1T, portable C++)", color="#2b6cb0")
    b2 = ax_1t.bar([i + w1 / 2 for i in x], h_cv1, w1, label="OpenCV (1T, NEON/HAL SIMD)", color="#dd6b20")
    add_bar_labels(ax_1t, b1, "{:.0f}")
    add_bar_labels(ax_1t, b2, "{:.0f}")
    ax_1t.set_ylabel("Throughput (Mpx/s, higher is better)")
    ax_1t.set_title("Single-Threaded: Portable C++ vs. SIMD/HAL")
    ax_1t.set_xticks(x)
    ax_1t.set_xticklabels(labels)
    ax_1t.margins(y=0.16)
    ax_1t.legend()
    ax_1t.grid(axis="y", linestyle="--", alpha=0.4)

    if ax_mt is not None:
        h_mt = [v["mpx_s"] if (v and v["mpx_s"] is not None) else 0.0 for v in cvmt_vals]
        b3 = ax_mt.bar(x, h_mt, 0.52, label="OpenCV (MT, SIMD/HAL + TBB)", color="#38a169")
        add_bar_labels(ax_mt, b3, "{:.0f}")
        ax_mt.set_ylabel("Throughput (Mpx/s, higher is better)")
        ax_mt.set_title("Multi-Threaded Ceiling: OpenCV MT (TBB)")
        ax_mt.set_xticks(x)
        ax_mt.set_xticklabels(labels)
        ax_mt.margins(y=0.16)
        ax_mt.legend()
        ax_mt.grid(axis="y", linestyle="--", alpha=0.4)

    fig.suptitle(f"Tier 3: {pixel_suffix} vs. OpenCV Hardware-Accelerated Ceiling — {res_label}", y=1.02)
    fig.tight_layout()
    fig.savefig(outdir / filename, dpi=160, bbox_inches="tight")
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
        ("img:: Fused\nPointOp", f"BM_Design_Fused_OverlayBright_RGB/{res_tag}", "#2b6cb0"),
        ("img:: Unfused\n2 Passes", f"BM_Design_Unfused_OverlayBright_RGB/{res_tag}", "#dd6b20"),
        ("Virtual\nDispatch", f"BM_Design_Virtual_OverlayBright_RGB/{res_tag}", "#c53030"),
    ]
    if f"BM_BoostGIL_Fused_OverlayBright_RGB/{res_tag}" in records:
        float_keys.insert(
            1,
            ("Boost.GIL\ntransform", f"BM_BoostGIL_Fused_OverlayBright_RGB/{res_tag}", "#805ad5"),
        )

    int_keys = [
        ("Fused\nPointOp", f"BM_Design_MemBound_Fused_RGB/{res_tag}", "#2b6cb0"),
        ("Unfused\n3 Passes", f"BM_Design_MemBound_Unfused_RGB/{res_tag}", "#dd6b20"),
        ("Virtual\nDispatch", f"BM_Design_MemBound_Virtual_RGB/{res_tag}", "#c53030"),
    ]

    if not all(k in records for _, k, _ in float_keys + int_keys):
        return False

    fig, axes = plt.subplots(1, 2, figsize=(11.2, 4.6))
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
        ax.margins(y=0.16)
        ax.grid(axis="y", linestyle="--", alpha=0.4)

    fig.suptitle(f"Loop Fusion vs. Eager Passes vs. Virtual Dispatch — {res_label}", y=1.02)
    fig.tight_layout()
    fig.savefig(outdir / "fusion_and_polymorphism.png", dpi=160, bbox_inches="tight")
    plt.close(fig)
    return True


def print_markdown_summary(context: dict[str, Any], records: dict[str, dict[str, Any]]) -> None:
    print(f"Host CPUs: {context.get('num_cpus', '?')} | Build: {context.get('build_mode', '?')}")
    print(
        f"OpenCV: {context.get('opencv', '?')} | Threads: {context.get('opencv_default_threads', '?')} | "
        f"Parallel: {context.get('opencv_parallel', '?')} | HAL: {context.get('opencv_hal', '?')} | "
        f"CPU Baseline: {context.get('opencv_cpu_baseline', '?')}"
    )
    print(f"Boost.GIL: {context.get('boost_gil', '?')} | CImg: {context.get('cimg', '?')}\n")

    print("| Benchmark | Median Time | CV (%) | Throughput (Mpx/s) |")
    print("|---|---:|---:|---:|")
    for name, rec in records.items():
        time_str = f"{rec['real_raw']:.2f} {rec['unit']}"
        cv_str = f"{rec['cv_pct']:.2f}%" if rec["cv_pct"] is not None else "—"
        mpx_str = f"{rec['mpx_s']:.1f}" if rec["mpx_s"] is not None else "—"
        print(f"| `{name}` | {time_str} | {cv_str} | {mpx_str} |")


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
        if plot_tier1_zero_overhead(plt, records, args.outdir):
            generated.append("tier1_zero_overhead_rgb_4k.png")
        if plot_tier2_portable_peers(plt, records, args.outdir):
            generated.append("tier2_portable_peers_rgb_4k.png")
        if plot_tier2_views_vs_boost_gil(plt, records, args.outdir):
            generated.append("tier2_views_vs_boost_gil_4k.png")
        if plot_tier3_opencv_ceiling(
            plt,
            records,
            args.outdir,
            "1920/1080",
            "1080p (1920x1080)",
            rgb_ops,
            "RGB",
            "tier3_opencv_ceiling_rgb_1080p.png",
        ):
            generated.append("tier3_opencv_ceiling_rgb_1080p.png")
        if plot_tier3_opencv_ceiling(
            plt,
            records,
            args.outdir,
            "3840/2160",
            "4K (3840x2160)",
            rgb_ops,
            "RGB",
            "tier3_opencv_ceiling_rgb_4k.png",
        ):
            generated.append("tier3_opencv_ceiling_rgb_4k.png")
        if plot_tier3_opencv_ceiling(
            plt,
            records,
            args.outdir,
            "3840/2160",
            "4K (3840x2160)",
            g16_ops,
            "Gray16",
            "tier3_opencv_ceiling_gray16_4k.png",
        ):
            generated.append("tier3_opencv_ceiling_gray16_4k.png")
        if plot_fusion_and_polymorphism(plt, records, args.outdir):
            generated.append("fusion_and_polymorphism.png")

    if generated:
        print(f"Generated {len(generated)} charts in {args.outdir}: {', '.join(generated)}\n")
    print_markdown_summary(context, records)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
