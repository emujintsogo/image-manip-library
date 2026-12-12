#!/usr/bin/env python3
# /// script
# requires-python = ">=3.10"
# dependencies = [
#   "matplotlib>=3.7",
# ]
# ///
"""Statistical analysis and 95%-CI plotting for multi-run bench_image campaigns.

Reads raw/run_*.json produced by run_multi_bench.sh (N independent OS process runs,
each with R randomized in-process repetitions and --benchmark_report_aggregates_only=false).

Outputs:
  - samples.csv         (tidy table of every individual raw repetition)
  - summary_stats.csv   (inter-run & pooled mean, SD, 95% Student-t CI, median, IQR, CV%, drift)
  - report.md           (publication-ready Markdown summary + bootstrap 95% CIs on ratios)
  - plots/*.png         (7 tier/view/fusion charts with 95% CI error bars + stability_drift_4k.png)
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import random
import statistics
from collections import defaultdict
from pathlib import Path
from typing import Any

TIME_UNIT_TO_MS = {
    "ns": 1e-6,
    "us": 1e-3,
    "ms": 1.0,
    "s": 1e3,
}

# Two-sided 95% Student-t critical values (alpha = 0.05, t_{0.975, df})
T_CRIT_95 = {
    1: 12.706205,
    2: 4.302653,
    3: 3.182446,
    4: 2.776445,
    5: 2.570582,
    6: 2.446912,
    7: 2.364624,
    8: 2.306004,
    9: 2.262157,
    10: 2.228139,
    11: 2.200985,
    12: 2.178813,
    13: 2.160369,
    14: 2.144787,
    15: 2.131450,
    16: 2.119905,
    17: 2.109816,
    18: 2.100922,
    19: 2.093024,
    20: 2.085963,
    24: 2.063899,
    29: 2.045230,
    30: 2.042272,
}


def t_crit_95(df: int) -> float:
    if df <= 0:
        return 0.0
    if df in T_CRIT_95:
        return T_CRIT_95[df]
    if df > 30:
        return 1.959964 + 2.372 / df
    keys = sorted(T_CRIT_95)
    for lo, hi in zip(keys, keys[1:]):
        if lo < df < hi:
            frac = (df - lo) / (hi - lo)
            return T_CRIT_95[lo] + frac * (T_CRIT_95[hi] - T_CRIT_95[lo])
    return 1.959964


def percentile(sorted_vals: list[float], p: float) -> float:
    """Linear-interpolation percentile (numpy/R type 7)."""
    n = len(sorted_vals)
    if n == 0:
        return float("nan")
    if n == 1:
        return sorted_vals[0]
    idx = (n - 1) * p
    lo = math.floor(idx)
    hi = math.ceil(idx)
    if lo == hi:
        return sorted_vals[lo]
    return sorted_vals[lo] + (idx - lo) * (sorted_vals[hi] - sorted_vals[lo])


def rank_values(vals: list[float]) -> list[float]:
    """Average ranks for Spearman correlation."""
    indexed = sorted(enumerate(vals), key=lambda pair: pair[1])
    ranks = [0.0] * len(vals)
    i = 0
    while i < len(indexed):
        j = i
        while j + 1 < len(indexed) and indexed[j + 1][1] == indexed[i][1]:
            j += 1
        avg_rank = (i + j) / 2.0 + 1.0
        for k in range(i, j + 1):
            ranks[indexed[k][0]] = avg_rank
        i = j + 1
    return ranks


def spearman_rho(xs: list[float], ys: list[float]) -> float:
    n = len(xs)
    if n < 3:
        return 0.0
    rx = rank_values(xs)
    ry = rank_values(ys)
    mx = statistics.fmean(rx)
    my = statistics.fmean(ry)
    num = sum((a - mx) * (b - my) for a, b in zip(rx, ry))
    den_x = math.sqrt(sum((a - mx) ** 2 for a in rx))
    den_y = math.sqrt(sum((b - my) ** 2 for b in ry))
    if den_x == 0.0 or den_y == 0.0:
        return 0.0
    return num / (den_x * den_y)


def ci95_student_t(vals: list[float]) -> tuple[float, float, float]:
    """Return (mean, sd, half_width_95) using Bessel-corrected SD and Student-t."""
    n = len(vals)
    if n == 0:
        return (float("nan"), float("nan"), float("nan"))
    mean_v = statistics.fmean(vals)
    if n == 1:
        return (mean_v, 0.0, 0.0)
    sd_v = statistics.stdev(vals)
    half = t_crit_95(n - 1) * (sd_v / math.sqrt(n))
    return (mean_v, sd_v, half)


def bootstrap_ratio_ci(
    num_runs: list[float],
    den_runs: list[float],
    n_boot: int = 10_000,
    seed: int = 42,
) -> tuple[float, float, float]:
    """Paired bootstrap 95% CI on mean(num) / mean(den) across process runs."""
    assert len(num_runs) == len(den_runs) and len(num_runs) > 0
    n = len(num_runs)
    point = statistics.fmean(num_runs) / statistics.fmean(den_runs)
    rng = random.Random(seed)
    ratios: list[float] = []
    for _ in range(n_boot):
        idxs = [rng.randrange(n) for _ in range(n)]
        m_num = sum(num_runs[i] for i in idxs) / n
        m_den = sum(den_runs[i] for i in idxs) / n
        if m_den > 0.0:
            ratios.append(m_num / m_den)
    ratios.sort()
    return (point, percentile(ratios, 0.025), percentile(ratios, 0.975))


def canonical_name(name: str) -> str:
    return name.removesuffix("/real_time")


def load_all_runs(raw_dir: Path) -> tuple[dict[str, Any], list[str], dict[str, dict[str, list[dict[str, Any]]]], list[dict[str, Any]]]:
    json_files = sorted(raw_dir.glob("run_*.json"))
    if not json_files:
        raise SystemExit(f"No run_*.json files found in {raw_dir}")

    context: dict[str, Any] = {}
    run_ids: list[str] = []
    per_bench: dict[str, dict[str, list[dict[str, Any]]]] = defaultdict(lambda: defaultdict(list))
    tidy_rows: list[dict[str, Any]] = []

    for jf in json_files:
        run_id = jf.stem.removeprefix("run_")
        run_ids.append(run_id)
        data = json.loads(jf.read_text(encoding="utf-8"))
        if not context:
            context = data.get("context", {})

        rep_counter: dict[str, int] = defaultdict(int)
        for entry in data.get("benchmarks", []):
            if entry.get("run_type", "iteration") != "iteration":
                continue
            name = canonical_name(entry.get("run_name", entry["name"]))
            rep_counter[name] += 1
            unit = entry.get("time_unit", "ms")
            scale = TIME_UNIT_TO_MS.get(unit, 1.0)
            real_raw = float(entry["real_time"])
            real_ms = real_raw * scale
            mpx_s = float(entry["items_per_second"]) / 1e6 if "items_per_second" in entry else None
            gb_s = float(entry["bytes_per_second"]) / 1e9 if "bytes_per_second" in entry else None
            row = {
                "run_id": run_id,
                "rep_idx": rep_counter[name],
                "benchmark": name,
                "real_ms": real_ms,
                "real_raw": real_raw,
                "unit": unit,
                "mpx_s": mpx_s,
                "gb_s": gb_s,
                "iterations": int(entry.get("iterations", 0)),
            }
            per_bench[name][run_id].append(row)
            tidy_rows.append(row)

    return context, run_ids, per_bench, tidy_rows


def summarize_benchmarks(
    run_ids: list[str],
    per_bench: dict[str, dict[str, list[dict[str, Any]]]],
) -> dict[str, dict[str, Any]]:
    stats_map: dict[str, dict[str, Any]] = {}
    for name, runs_dict in per_bench.items():
        run_medians_ms: list[float] = []
        run_means_ms: list[float] = []
        run_medians_raw: list[float] = []
        run_medians_mpx: list[float] = []
        pooled_ms: list[float] = []
        unit = "ms"

        present_run_ids = [rid for rid in run_ids if rid in runs_dict and runs_dict[rid]]
        for rid in present_run_ids:
            rows = runs_dict[rid]
            unit = rows[0]["unit"]
            ms_vals = [r["real_ms"] for r in rows]
            raw_vals = [r["real_raw"] for r in rows]
            mpx_vals = [r["mpx_s"] for r in rows if r["mpx_s"] is not None]
            run_medians_ms.append(statistics.median(ms_vals))
            run_means_ms.append(statistics.fmean(ms_vals))
            run_medians_raw.append(statistics.median(raw_vals))
            if mpx_vals:
                run_medians_mpx.append(statistics.median(mpx_vals))
            pooled_ms.extend(ms_vals)

        mean_med_ms, sd_med_ms, ci_half_ms = ci95_student_t(run_medians_ms)
        mean_raw, sd_raw, ci_half_raw = ci95_student_t(run_medians_raw)
        grand_mean_ms, grand_sd_ms, grand_ci_half_ms = ci95_student_t(run_means_ms)

        sorted_meds = sorted(run_medians_ms)
        med_of_meds = statistics.median(sorted_meds)
        q1_med = percentile(sorted_meds, 0.25)
        q3_med = percentile(sorted_meds, 0.75)
        iqr_med = q3_med - q1_med
        fence_lo = q1_med - 1.5 * iqr_med
        fence_hi = q3_med + 1.5 * iqr_med
        outlier_runs = [
            rid
            for rid, val in zip(present_run_ids, run_medians_ms)
            if val < fence_lo or val > fence_hi
        ]

        sorted_pooled = sorted(pooled_ms)
        pooled_mean = statistics.fmean(sorted_pooled)
        pooled_sd = statistics.stdev(sorted_pooled) if len(sorted_pooled) > 1 else 0.0
        pooled_med = statistics.median(sorted_pooled)
        pooled_iqr = percentile(sorted_pooled, 0.75) - percentile(sorted_pooled, 0.25)

        if run_medians_mpx:
            mean_mpx, sd_mpx, ci_half_mpx = ci95_student_t(run_medians_mpx)
        else:
            mean_mpx, sd_mpx, ci_half_mpx = None, None, None

        half_n = len(run_medians_ms) // 2
        if half_n >= 1:
            early_m = statistics.fmean(run_medians_ms[:half_n])
            late_m = statistics.fmean(run_medians_ms[half_n:])
            drift_ratio = late_m / early_m if early_m > 0 else 1.0
        else:
            drift_ratio = 1.0

        rho = spearman_rho([float(i + 1) for i in range(len(run_medians_ms))], run_medians_ms)

        stats_map[name] = {
            "benchmark": name,
            "n_runs": len(present_run_ids),
            "n_samples": len(pooled_ms),
            "unit": unit,
            "mean_med_ms": mean_med_ms,
            "sd_med_ms": sd_med_ms,
            "ci95_half_ms": ci_half_ms,
            "ci95_low_ms": mean_med_ms - ci_half_ms,
            "ci95_high_ms": mean_med_ms + ci_half_ms,
            "mean_raw": mean_raw,
            "sd_raw": sd_raw,
            "ci95_half_raw": ci_half_raw,
            "med_of_meds_ms": med_of_meds,
            "iqr_med_ms": iqr_med,
            "inter_run_cv_pct": (sd_med_ms / mean_med_ms * 100.0) if mean_med_ms > 0 else 0.0,
            "grand_mean_ms": grand_mean_ms,
            "grand_sd_ms": grand_sd_ms,
            "grand_ci95_half_ms": grand_ci_half_ms,
            "pooled_mean_ms": pooled_mean,
            "pooled_sd_ms": pooled_sd,
            "pooled_med_ms": pooled_med,
            "pooled_iqr_ms": pooled_iqr,
            "pooled_p05_ms": percentile(sorted_pooled, 0.05),
            "pooled_p95_ms": percentile(sorted_pooled, 0.95),
            "pooled_min_ms": sorted_pooled[0],
            "pooled_max_ms": sorted_pooled[-1],
            "pooled_cv_pct": (pooled_sd / pooled_mean * 100.0) if pooled_mean > 0 else 0.0,
            "mean_mpx_s": mean_mpx,
            "sd_mpx_s": sd_mpx,
            "ci95_half_mpx_s": ci_half_mpx,
            "drift_late_over_early": drift_ratio,
            "spearman_rho": rho,
            "outlier_runs": ";".join(outlier_runs),
            "run_medians_ms": run_medians_ms,
            "run_medians_mpx": run_medians_mpx,
            "present_run_ids": present_run_ids,
        }
    return stats_map


def write_samples_csv(path: Path, tidy_rows: list[dict[str, Any]]) -> None:
    fields = ["run_id", "rep_idx", "benchmark", "real_ms", "real_raw", "unit", "mpx_s", "gb_s", "iterations"]
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        for row in tidy_rows:
            writer.writerow(row)


def write_summary_csv(path: Path, stats_map: dict[str, dict[str, Any]]) -> None:
    fields = [
        "benchmark",
        "n_runs",
        "n_samples",
        "unit",
        "mean_med_ms",
        "sd_med_ms",
        "ci95_half_ms",
        "ci95_low_ms",
        "ci95_high_ms",
        "med_of_meds_ms",
        "iqr_med_ms",
        "inter_run_cv_pct",
        "grand_mean_ms",
        "grand_sd_ms",
        "grand_ci95_half_ms",
        "pooled_mean_ms",
        "pooled_sd_ms",
        "pooled_med_ms",
        "pooled_iqr_ms",
        "pooled_p05_ms",
        "pooled_p95_ms",
        "pooled_min_ms",
        "pooled_max_ms",
        "pooled_cv_pct",
        "mean_mpx_s",
        "sd_mpx_s",
        "ci95_half_mpx_s",
        "drift_late_over_early",
        "spearman_rho",
        "outlier_runs",
    ]
    with path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=fields)
        writer.writeheader()
        for rec in stats_map.values():
            writer.writerow({k: rec[k] for k in fields})


def add_bar_labels(ax: Any, bars: Any, yerrs: list[float], fmt: str = "{:.1f}", fontsize: int = 8) -> None:
    for bar, err in zip(bars, yerrs):
        height = bar.get_height()
        if height > 0:
            ax.annotate(
                fmt.format(height),
                xy=(bar.get_x() + bar.get_width() / 2.0, height + err),
                xytext=(0, 3),
                textcoords="offset points",
                ha="center",
                va="bottom",
                fontsize=fontsize,
            )


def generate_plots(
    stats_map: dict[str, dict[str, Any]],
    run_ids: list[str],
    outdir: Path,
) -> list[str]:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    outdir.mkdir(parents=True, exist_ok=True)
    generated: list[str] = []
    err_kw = {"capsize": 3, "elinewidth": 1.1, "ecolor": "#1a202c"}

    # 1. Tier 1 Zero Overhead (4K RGB)
    ops_rgb = [
        ("FlipH", "FlipH"),
        ("FlipV", "FlipV"),
        ("Rotate90CW", "Rotate90"),
        ("Brightness", "Brightness"),
        ("Grayscale", "Grayscale"),
        ("Overlay", "Overlay"),
    ]
    res4k = "3840/2160"
    present = [
        (k, d)
        for k, d in ops_rgb
        if f"BM_Img_{k}_RGB/{res4k}" in stats_map and f"BM_Design_{k}_RawPtr_RGB/{res4k}" in stats_map
    ]
    if present:
        fig, ax = plt.subplots(figsize=(9.2, 4.9))
        x = list(range(len(present)))
        w = 0.36
        img_t = [stats_map[f"BM_Img_{k}_RGB/{res4k}"]["mean_med_ms"] for k, _ in present]
        img_e = [stats_map[f"BM_Img_{k}_RGB/{res4k}"]["ci95_half_ms"] for k, _ in present]
        raw_t = [stats_map[f"BM_Design_{k}_RawPtr_RGB/{res4k}"]["mean_med_ms"] for k, _ in present]
        raw_e = [stats_map[f"BM_Design_{k}_RawPtr_RGB/{res4k}"]["ci95_half_ms"] for k, _ in present]

        b1 = ax.bar([i - w / 2 for i in x], img_t, w, yerr=img_e, error_kw=err_kw, label="img:: (C++20 API)", color="#2b6cb0")
        b2 = ax.bar([i + w / 2 for i in x], raw_t, w, yerr=raw_e, error_kw=err_kw, label="Raw uint8_t* Scalar Loop", color="#718096")
        add_bar_labels(ax, b1, img_e, "{:.2f}")
        add_bar_labels(ax, b2, raw_e, "{:.2f}")
        for idx, (it, ie, rt, re) in enumerate(zip(img_t, img_e, raw_t, raw_e)):
            ratio = it / rt
            top = max(it + ie, rt + re)
            ax.annotate(f"{ratio:.2f}x", xy=(idx, top), xytext=(0, 15), textcoords="offset points", ha="center", va="bottom", fontsize=8, color="#2d3748", fontweight="bold")
        ax.set_ylabel("Mean of 10 Run Medians ± 95% CI (ms, lower is better)")
        ax.set_title("Tier 1: Abstraction Overhead — img:: vs. Raw Scalar C++ (4K, N=10 runs × 10 reps)")
        ax.set_xticks(x)
        ax.set_xticklabels([d for _, d in present])
        ax.margins(y=0.24)
        ax.legend()
        ax.grid(axis="y", linestyle="--", alpha=0.4)
        fig.tight_layout()
        fig.savefig(outdir / "tier1_zero_overhead_rgb_4k.png", dpi=160)
        plt.close(fig)
        generated.append("tier1_zero_overhead_rgb_4k.png")

    # 2. Tier 2 Portable Peers (4K RGB)
    series_defs = [
        ("img:: (1T, interleaved)", f"BM_Img_{{op}}_RGB/{res4k}", "#2b6cb0"),
        ("Boost.GIL (1T, interleaved)", f"BM_BoostGIL_{{op}}_RGB/{res4k}", "#805ad5"),
        ("CImg (1T, planar)", f"BM_CImg_{{op}}_RGB/{res4k}", "#319795"),
    ]
    active = []
    for label, pat, col in series_defs:
        vals = [stats_map.get(pat.format(op=k)) for k, _ in ops_rgb]
        if any(v is not None for v in vals):
            active.append((label, vals, col))
    if len(active) >= 2:
        fig, ax = plt.subplots(figsize=(9.5, 4.9))
        x = list(range(len(ops_rgb)))
        w = 0.78 / len(active)
        for idx, (label, vals, col) in enumerate(active):
            off = (idx - (len(active) - 1) / 2.0) * w
            h = [v["mean_mpx_s"] if (v and v["mean_mpx_s"] is not None) else 0.0 for v in vals]
            e = [v["ci95_half_mpx_s"] if (v and v["ci95_half_mpx_s"] is not None) else 0.0 for v in vals]
            bars = ax.bar([i + off for i in x], h, w, yerr=e, error_kw=err_kw, label=label, color=col)
            add_bar_labels(ax, bars, e, "{:.0f}")
        ax.set_ylabel("Throughput ± 95% CI (Mpx/s, higher is better)")
        ax.set_title("Tier 2: Portable Single-Threaded C++ Peers — 4K (N=10 runs × 10 reps)")
        ax.set_xticks(x)
        ax.set_xticklabels([d for _, d in ops_rgb])
        ax.margins(y=0.18)
        ax.legend()
        ax.grid(axis="y", linestyle="--", alpha=0.4)
        fig.tight_layout()
        fig.savefig(outdir / "tier2_portable_peers_rgb_4k.png", dpi=160)
        plt.close(fig)
        generated.append("tier2_portable_peers_rgb_4k.png")

    # 3. Tier 2 Views vs Boost.GIL
    pairs = [
        ("FlipH", f"BM_Design_FlipH_ViewThenRead_RGB/{res4k}", f"BM_BoostGIL_FlipH_ViewThenRead_RGB/{res4k}", f"BM_Design_FlipH_CopyThenRead_RGB/{res4k}"),
        ("Rotate90CW", f"BM_Design_Rotate90CW_ViewThenRead_RGB/{res4k}", f"BM_BoostGIL_Rotate90CW_ViewThenRead_RGB/{res4k}", f"BM_Design_Rotate90CW_CopyThenRead_RGB/{res4k}"),
    ]
    if all(a in stats_map and b in stats_map and c in stats_map for _, a, b, c in pairs):
        fig, ax = plt.subplots(figsize=(8.0, 4.6))
        x = list(range(len(pairs)))
        w = 0.25
        for offset, idx_key, lbl, col in [
            (-w, 1, "img::ImageView + Read", "#2b6cb0"),
            (0.0, 2, "Boost.GIL View + Read", "#805ad5"),
            (w, 3, "img:: Eager Copy + Read", "#dd6b20"),
        ]:
            h = [stats_map[p[idx_key]]["mean_med_ms"] for p in pairs]
            e = [stats_map[p[idx_key]]["ci95_half_ms"] for p in pairs]
            bars = ax.bar([i + offset for i in x], h, w, yerr=e, error_kw=err_kw, label=lbl, color=col)
            add_bar_labels(ax, bars, e, "{:.2f}")
        ax.set_ylabel("Mean of 10 Run Medians ± 95% CI (ms, lower is better)")
        ax.set_title("Tier 2: Zero-Copy View Traversal — img::ImageView vs. Boost.GIL (4K, N=10×10)")
        ax.set_xticks(x)
        ax.set_xticklabels([p[0] for p in pairs])
        ax.margins(y=0.18)
        ax.legend()
        ax.grid(axis="y", linestyle="--", alpha=0.4)
        fig.tight_layout()
        fig.savefig(outdir / "tier2_views_vs_boost_gil_4k.png", dpi=160)
        plt.close(fig)
        generated.append("tier2_views_vs_boost_gil_4k.png")

    # 4–6. Tier 3 OpenCV Ceilings
    g16_ops = [("FlipH", "FlipH"), ("Rotate90CW", "Rotate90"), ("Brightness", "Brightness")]
    for res_tag, res_label, ops, pix, fname in [
        ("1920/1080", "1080p (1920x1080)", ops_rgb, "RGB", "tier3_opencv_ceiling_rgb_1080p.png"),
        ("3840/2160", "4K (3840x2160)", ops_rgb, "RGB", "tier3_opencv_ceiling_rgb_4k.png"),
        ("3840/2160", "4K (3840x2160)", g16_ops, "Gray16", "tier3_opencv_ceiling_gray16_4k.png"),
    ]:
        img_v = [stats_map.get(f"BM_Img_{op}_{pix}/{res_tag}") for op, _ in ops]
        cv1_v = [stats_map.get(f"BM_OpenCV_1T_{op}_{pix}/{res_tag}") for op, _ in ops]
        cvmt_v = [stats_map.get(f"BM_OpenCV_MT_{op}_{pix}/{res_tag}") for op, _ in ops]
        if not any(img_v) or not any(cv1_v):
            continue
        fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(max(11.4, 2.0 * len(ops)), 4.9))
        x = list(range(len(ops)))
        w = 0.36
        h_img = [v["mean_mpx_s"] if (v and v["mean_mpx_s"] is not None) else 0.0 for v in img_v]
        e_img = [v["ci95_half_mpx_s"] if (v and v["ci95_half_mpx_s"] is not None) else 0.0 for v in img_v]
        h_cv1 = [v["mean_mpx_s"] if (v and v["mean_mpx_s"] is not None) else 0.0 for v in cv1_v]
        e_cv1 = [v["ci95_half_mpx_s"] if (v and v["ci95_half_mpx_s"] is not None) else 0.0 for v in cv1_v]
        b1 = ax1.bar([i - w / 2 for i in x], h_img, w, yerr=e_img, error_kw=err_kw, label="img:: (1T, portable C++)", color="#2b6cb0")
        b2 = ax1.bar([i + w / 2 for i in x], h_cv1, w, yerr=e_cv1, error_kw=err_kw, label="OpenCV (1T, NEON/HAL SIMD)", color="#dd6b20")
        add_bar_labels(ax1, b1, e_img, "{:.0f}")
        add_bar_labels(ax1, b2, e_cv1, "{:.0f}")
        ax1.set_ylabel("Throughput ± 95% CI (Mpx/s, higher is better)")
        ax1.set_title("Single-Threaded: Portable C++ vs. SIMD/HAL")
        ax1.set_xticks(x)
        ax1.set_xticklabels([d for _, d in ops])
        ax1.margins(y=0.18)
        ax1.legend()
        ax1.grid(axis="y", linestyle="--", alpha=0.4)

        h_mt = [v["mean_mpx_s"] if (v and v["mean_mpx_s"] is not None) else 0.0 for v in cvmt_v]
        e_mt = [v["ci95_half_mpx_s"] if (v and v["ci95_half_mpx_s"] is not None) else 0.0 for v in cvmt_v]
        b3 = ax2.bar(x, h_mt, 0.52, yerr=e_mt, error_kw=err_kw, label="OpenCV (MT, SIMD/HAL + TBB)", color="#38a169")
        add_bar_labels(ax2, b3, e_mt, "{:.0f}")
        ax2.set_ylabel("Throughput ± 95% CI (Mpx/s, higher is better)")
        ax2.set_title("Multi-Threaded Ceiling: OpenCV MT (TBB)")
        ax2.set_xticks(x)
        ax2.set_xticklabels([d for _, d in ops])
        ax2.margins(y=0.18)
        ax2.legend()
        ax2.grid(axis="y", linestyle="--", alpha=0.4)

        fig.suptitle(f"Tier 3: {pix} vs. OpenCV Hardware-Accelerated Ceiling — {res_label} (N=10×10)", y=1.02)
        fig.tight_layout()
        fig.savefig(outdir / fname, dpi=160, bbox_inches="tight")
        plt.close(fig)
        generated.append(fname)

    # 7. Fusion & Virtual Dispatch
    float_keys = [
        ("img:: Fused\nPointOp", f"BM_Design_Fused_OverlayBright_RGB/{res4k}", "#2b6cb0"),
        ("Boost.GIL\ntransform", f"BM_BoostGIL_Fused_OverlayBright_RGB/{res4k}", "#805ad5"),
        ("img:: Unfused\n2 Passes", f"BM_Design_Unfused_OverlayBright_RGB/{res4k}", "#dd6b20"),
        ("Virtual\nDispatch", f"BM_Design_Virtual_OverlayBright_RGB/{res4k}", "#c53030"),
    ]
    float_keys = [item for item in float_keys if item[1] in stats_map]
    int_keys = [
        ("Fused\nPointOp", f"BM_Design_MemBound_Fused_RGB/{res4k}", "#2b6cb0"),
        ("Unfused\n3 Passes", f"BM_Design_MemBound_Unfused_RGB/{res4k}", "#dd6b20"),
        ("Virtual\nDispatch", f"BM_Design_MemBound_Virtual_RGB/{res4k}", "#c53030"),
    ]
    if all(k in stats_map for _, k, _ in int_keys) and len(float_keys) >= 3:
        fig, axes = plt.subplots(1, 2, figsize=(11.4, 4.7))
        for ax, title, items in [
            (axes[0], "Compute-Bound Float Chain\n(Overlay | Brightness)", float_keys),
            (axes[1], "Memory-Bound Integer Chain\n(Invert | Xor | Invert)", int_keys),
        ]:
            labels = [lbl for lbl, _, _ in items]
            h = [stats_map[k]["mean_med_ms"] for _, k, _ in items]
            e = [stats_map[k]["ci95_half_ms"] for _, k, _ in items]
            cols = [c for _, _, c in items]
            bars = ax.bar(labels, h, yerr=e, error_kw=err_kw, color=cols, width=0.55)
            add_bar_labels(ax, bars, e, "{:.2f} ms")
            ax.set_ylabel("Mean of 10 Run Medians ± 95% CI (ms, lower is better)")
            ax.set_title(title)
            ax.margins(y=0.18)
            ax.grid(axis="y", linestyle="--", alpha=0.4)
        fig.suptitle("Loop Fusion vs. Eager Passes vs. Virtual Dispatch — 4K (N=10 runs × 10 reps)", y=1.02)
        fig.tight_layout()
        fig.savefig(outdir / "fusion_and_polymorphism.png", dpi=160, bbox_inches="tight")
        plt.close(fig)
        generated.append("fusion_and_polymorphism.png")

    # 8. Stability / Thermal Drift Diagnostic Plot across Runs 1..N
    tracked = [
        ("img:: Grayscale 4K", f"BM_Img_Grayscale_RGB/{res4k}"),
        ("img:: Brightness 4K", f"BM_Img_Brightness_RGB/{res4k}"),
        ("img:: FlipH 4K", f"BM_Img_FlipH_RGB/{res4k}"),
        ("img:: Rotate90 4K", f"BM_Img_Rotate90CW_RGB/{res4k}"),
        ("Fused MemBound 4K", f"BM_Design_MemBound_Fused_RGB/{res4k}"),
        ("Fused Overlay|Bright 4K", f"BM_Design_Fused_OverlayBright_RGB/{res4k}"),
        ("ImageView FlipH+Read 4K", f"BM_Design_FlipH_ViewThenRead_RGB/{res4k}"),
        ("OpenCV 1T Grayscale 4K", f"BM_OpenCV_1T_Grayscale_RGB/{res4k}"),
    ]
    tracked = [(lbl, k) for lbl, k in tracked if k in stats_map]
    if tracked:
        fig, ax = plt.subplots(figsize=(10.5, 4.8))
        xs = list(range(1, len(run_ids) + 1))
        ax.axhspan(0.98, 1.02, color="#e2e8f0", alpha=0.65, label="±2% stability band")
        ax.axhline(1.0, color="#4a5568", linestyle="--", linewidth=1.0)
        for lbl, key in tracked:
            meds = stats_map[key]["run_medians_ms"]
            base = statistics.fmean(meds)
            norm = [v / base for v in meds]
            ax.plot(xs[: len(norm)], norm, marker="o", linewidth=1.6, markersize=4.5, label=lbl)
        ax.set_xlabel("Independent Process Run Index (with thermal cooldown between runs)")
        ax.set_ylabel("Normalized Run Median (run_median / grand_mean)")
        ax.set_title("Multi-Run Stationarity & Thermal Drift Audit — Key 4K RGB Benchmarks")
        ax.set_xticks(xs)
        ax.set_ylim(0.90, 1.10)
        ax.grid(True, linestyle="--", alpha=0.35)
        ax.legend(ncol=3, fontsize=8, loc="upper center", bbox_to_anchor=(0.5, -0.15))
        fig.tight_layout()
        fig.savefig(outdir / "stability_drift_4k.png", dpi=160, bbox_inches="tight")
        plt.close(fig)
        generated.append("stability_drift_4k.png")

    return generated


def write_report(
    path: Path,
    context: dict[str, Any],
    env: dict[str, Any],
    stats_map: dict[str, dict[str, Any]],
    generated_plots: list[str],
) -> None:
    res4k = "3840/2160"
    lines: list[str] = []
    lines.append("# Multi-Run Benchmark Statistical Report\n")
    proto = env.get("protocol", {})
    host = env.get("host", {})
    lines.append(f"- **Branch / Commit:** `{env.get('git_branch', '?')}` (`{env.get('git_sha', '?')[:12]}`)")
    lines.append(f"- **Captured UTC:** `{env.get('captured_utc', '?')}`")
    lines.append(f"- **Host:** {host.get('cpu_brand', '?')} | CPUs: {host.get('ncpu', '?')} | RAM: {int(host.get('memsize_bytes', 0)) / (1024**3):.0f} GiB")
    lines.append(f"- **Build:** {context.get('build_mode', '?')} | OpenCV: `{context.get('opencv', '?')}` ({context.get('opencv_parallel', '?')}, HAL `{context.get('opencv_hal', '?')}`, `{context.get('opencv_cpu_baseline', '?')}`) | Boost.GIL: `{context.get('boost_gil', '?')}` | CImg: `{context.get('cimg', '?')}`")
    lines.append(
        f"- **Sampling Protocol:** **{proto.get('n_process_runs', '?')} independent OS process runs** × "
        f"**{proto.get('in_process_repetitions', '?')} randomly interleaved repetitions** = "
        f"**{proto.get('total_samples_per_benchmark', '?')} timed samples per benchmark** "
        f"(`min_time={proto.get('min_time', '?')}`, `min_warmup={proto.get('min_warmup_time', '?')}`, cooldown `{proto.get('cooldown_seconds', '?')}s`)."
    )
    lines.append(f"- **Generated Plots:** {', '.join(f'`plots/{p}`' for p in generated_plots)}\n")

    # Headline Bootstrap Ratio Table
    lines.append("## 1. Headline Comparison Ratios (10,000 Paired Bootstrap Resamples, 95% CI)\n")
    lines.append("| Category | Comparison (A vs. B) | A Mean ± 95% CI | B Mean ± 95% CI | Ratio (A / B) [95% CI] | Interpretation |")
    lines.append("|---|---|---:|---:|---:|---|")

    ratio_defs = [
        ("Tier 1 Overhead", "img:: FlipH vs. Raw C", f"BM_Img_FlipH_RGB/{res4k}", f"BM_Design_FlipH_RawPtr_RGB/{res4k}", "overhead"),
        ("Tier 1 Overhead", "img:: FlipV vs. Raw C", f"BM_Img_FlipV_RGB/{res4k}", f"BM_Design_FlipV_RawPtr_RGB/{res4k}", "overhead"),
        ("Tier 1 Overhead", "img:: Rotate90 vs. Raw C", f"BM_Img_Rotate90CW_RGB/{res4k}", f"BM_Design_Rotate90CW_RawPtr_RGB/{res4k}", "overhead"),
        ("Tier 1 Overhead", "img:: Brightness vs. Raw C", f"BM_Img_Brightness_RGB/{res4k}", f"BM_Design_Brightness_RawPtr_RGB/{res4k}", "overhead"),
        ("Tier 1 Overhead", "img:: Grayscale vs. Raw C", f"BM_Img_Grayscale_RGB/{res4k}", f"BM_Design_Grayscale_RawPtr_RGB/{res4k}", "overhead"),
        ("Tier 1 Overhead", "img:: Overlay vs. Raw C", f"BM_Img_Overlay_RGB/{res4k}", f"BM_Design_Overlay_RawPtr_RGB/{res4k}", "overhead"),
        ("Views", "Eager FlipH+Read / ImageView+Read", f"BM_Design_FlipH_CopyThenRead_RGB/{res4k}", f"BM_Design_FlipH_ViewThenRead_RGB/{res4k}", "speedup"),
        ("Views", "Eager Rot90+Read / ImageView+Read", f"BM_Design_Rotate90CW_CopyThenRead_RGB/{res4k}", f"BM_Design_Rotate90CW_ViewThenRead_RGB/{res4k}", "speedup"),
        ("Fusion (Mem-Bound)", "Unfused 3-Pass / Fused PointOp", f"BM_Design_MemBound_Unfused_RGB/{res4k}", f"BM_Design_MemBound_Fused_RGB/{res4k}", "speedup"),
        ("Fusion (Mem-Bound)", "Virtual Dispatch / Fused PointOp", f"BM_Design_MemBound_Virtual_RGB/{res4k}", f"BM_Design_MemBound_Fused_RGB/{res4k}", "speedup"),
        ("Fusion (Compute)", "Unfused 2-Pass / Fused Overlay|Bright", f"BM_Design_Unfused_OverlayBright_RGB/{res4k}", f"BM_Design_Fused_OverlayBright_RGB/{res4k}", "speedup"),
        ("Fusion (Compute)", "Virtual Dispatch / Fused Overlay|Bright", f"BM_Design_Virtual_OverlayBright_RGB/{res4k}", f"BM_Design_Fused_OverlayBright_RGB/{res4k}", "speedup"),
    ]
    for cat, label, ka, kb, mode in ratio_defs:
        if ka not in stats_map or kb not in stats_map:
            continue
        ra, rb = stats_map[ka], stats_map[kb]
        pt, lo, hi = bootstrap_ratio_ci(ra["run_medians_ms"], rb["run_medians_ms"])
        interp = f"{pt:.2f}x faster" if mode == "speedup" else f"{pt:.2f}x of raw C"
        lines.append(
            f"| {cat} | {label} | {ra['mean_med_ms']:.2f} ± {ra['ci95_half_ms']:.2f} ms | "
            f"{rb['mean_med_ms']:.2f} ± {rb['ci95_half_ms']:.2f} ms | **{pt:.2f}x** [{lo:.2f}x, {hi:.2f}x] | {interp} |"
        )
    lines.append("")

    # Thermal Stability & Drift Summary
    drifts = [rec["drift_late_over_early"] for rec in stats_map.values()]
    cvs = [rec["inter_run_cv_pct"] for rec in stats_map.values()]
    flagged_drift = [rec for rec in stats_map.values() if abs(rec["drift_late_over_early"] - 1.0) > 0.03]
    outlier_benches = [rec for rec in stats_map.values() if rec["outlier_runs"]]
    lines.append("## 2. Thermal Stability & Variance Audit\n")
    lines.append(f"- **Total benchmarks summarized:** {len(stats_map)} ({sum(r['n_samples'] for r in stats_map.values()):,} total raw timed repetitions)")
    lines.append(f"- **Median inter-run CV across all {len(stats_map)} benchmarks:** {statistics.median(cvs):.2f}% (95th percentile: {percentile(sorted(cvs), 0.95):.2f}%)")
    lines.append(f"- **Median late/early drift ratio (Runs 6–10 / Runs 1–5):** {statistics.median(drifts):.4f} (min {min(drifts):.4f}, max {max(drifts):.4f})")
    lines.append(f"- **Benchmarks with >3% late/early drift:** {len(flagged_drift)} / {len(stats_map)}")
    lines.append(f"- **Benchmarks with Tukey 1.5×IQR outlier run(s) (retained, annotated):** {len(outlier_benches)} / {len(stats_map)}\n")

    if flagged_drift:
        lines.append("### Drift-Flagged Benchmarks (>3% Late vs. Early)\n")
        lines.append("| Benchmark | Early Mean (ms) | Late Mean (ms) | Late/Early | Spearman ρ |")
        lines.append("|---|---:|---:|---:|---:|")
        for rec in sorted(flagged_drift, key=lambda r: abs(r["drift_late_over_early"] - 1.0), reverse=True)[:15]:
            meds = rec["run_medians_ms"]
            h = len(meds) // 2
            lines.append(
                f"| `{rec['benchmark']}` | {statistics.fmean(meds[:h]):.3f} | {statistics.fmean(meds[h:]):.3f} | "
                f"{rec['drift_late_over_early']:.3f} | {rec['spearman_rho']:+.2f} |"
            )
        lines.append("")

    # Full Table
    lines.append("## 3. Complete Statistical Summary (All Benchmarks)\n")
    lines.append("| Benchmark | N (Runs×Reps) | Mean ± 95% CI | Median [IQR] | Inter-Run CV | Pooled CV | Throughput (Mpx/s) | Drift (L/E) | Outliers |")
    lines.append("|---|---:|---:|---:|---:|---:|---:|---:|---|")
    for rec in stats_map.values():
        u = rec["unit"]
        scale_inv = 1.0 / TIME_UNIT_TO_MS.get(u, 1.0)
        mean_disp = rec["mean_med_ms"] * scale_inv
        ci_disp = rec["ci95_half_ms"] * scale_inv
        med_disp = rec["med_of_meds_ms"] * scale_inv
        iqr_disp = rec["iqr_med_ms"] * scale_inv
        mpx_str = f"{rec['mean_mpx_s']:.1f} ± {rec['ci95_half_mpx_s']:.1f}" if rec["mean_mpx_s"] is not None else "—"
        out_str = rec["outlier_runs"] if rec["outlier_runs"] else "—"
        lines.append(
            f"| `{rec['benchmark']}` | {rec['n_runs']}×{rec['n_samples'] // max(rec['n_runs'], 1)} | "
            f"{mean_disp:.2f} ± {ci_disp:.2f} {u} | {med_disp:.2f} [{iqr_disp:.2f}] {u} | "
            f"{rec['inter_run_cv_pct']:.2f}% | {rec['pooled_cv_pct']:.2f}% | {mpx_str} | "
            f"{rec['drift_late_over_early']:.3f} | {out_str} |"
        )
    lines.append("")
    path.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze multi-run bench_image campaign JSONs.")
    parser.add_argument("--dir", type=Path, required=True, help="Campaign output directory containing raw/run_*.json")
    parser.add_argument("--no-plots", action="store_true", help="Skip matplotlib PNG generation")
    args = parser.parse_args()

    raw_dir = args.dir / "raw"
    env_path = args.dir / "environment.json"
    env = json.loads(env_path.read_text(encoding="utf-8")) if env_path.exists() else {}

    context, run_ids, per_bench, tidy_rows = load_all_runs(raw_dir)
    stats_map = summarize_benchmarks(run_ids, per_bench)

    write_samples_csv(args.dir / "samples.csv", tidy_rows)
    write_summary_csv(args.dir / "summary_stats.csv", stats_map)

    generated_plots: list[str] = []
    if not args.no_plots:
        generated_plots = generate_plots(stats_map, run_ids, args.dir / "plots")

    write_report(args.dir / "report.md", context, env, stats_map, generated_plots)
    print(f"Analyzed {len(run_ids)} runs, {len(stats_map)} benchmarks, {len(tidy_rows)} raw samples.")
    print(f"Wrote samples.csv, summary_stats.csv, report.md, and {len(generated_plots)} plots to {args.dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
