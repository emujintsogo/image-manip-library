"""Draw the neuroimaging benchmark's charts as SVG, and optionally PNG.

usage: python benchmarks/neuro/plot_neuro_charts.py --timings TIMINGS.txt --data BASE --out DIR
           [--machine NAME] [--chrome PATH]

TIMINGS.txt is bench_neuro's output for a scan. BASE is that scan's raw
slices from nifti_to_raw.py (BASE.u16 and BASE.txt); the accuracy chart needs it.
With --chrome, each SVG is also rendered to a PNG at 2x. Give it a
chrome-headless-shell binary: full Chrome counts its window frame in
--window-size and cuts off the bottom of the image. Needs numpy.

Charts written to DIR:
  chart_time_per_volume   time per volume for each variant
  chart_time_breakdown    where the time goes: OpenCV's four calls vs our table
  chart_shortcut_error    error of OpenCV's 8-bit shortcut at each raw intensity
"""

import argparse
import math
import re
import subprocess
from pathlib import Path

import numpy as np

FONT = 'system-ui, -apple-system, "Segoe UI", Helvetica, Arial, sans-serif'
SURFACE = "#ffffff"
INK = "#191919"
INK2 = "#666666"
GRID = "#e7e7e7"
AXIS = "#c2c2c2"
BAND = "#f3f3f3"
OURS = "#257de0"       # our library
REFERENCE = "#84b9f3"  # hand-written loop, a lighter step of the same blue
OPENCV = "#949494"     # OpenCV
INEXACT = "#cdcdcd"    # OpenCV's inexact shortcut
EMPHASIS = "#f47230"   # the step or values the chart is about

CHAR_W = 0.5  # rough width of one character, as a fraction of the font size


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


# ---------- SVG helpers ----------

def esc(s):
    return str(s).replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def text_w(s, size):
    return len(s) * size * CHAR_W


def text(x, y, s, size=14, fill=INK, weight=400, anchor="start", extra=""):
    return (f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" font-weight="{weight}" '
            f'fill="{fill}" text-anchor="{anchor}" {extra}>{esc(s)}</text>')


def bar_from_baseline(x, y, w, h, fill, r=4):
    """Horizontal bar, square at the baseline, rounded at the data end."""
    r = min(r, w / 2, h / 2)
    return (f'<path d="M{x:.1f},{y:.1f} h{w - r:.1f} a{r},{r} 0 0 1 {r},{r} v{h - 2 * r:.1f} '
            f'a{r},{r} 0 0 1 {-r},{r} h{-(w - r):.1f} z" fill="{fill}"/>')


def column_from_baseline(x, y_base, w, h, fill, r=2):
    """Vertical column, square at the baseline, rounded at the top."""
    r = min(r, w / 2, h / 2)
    top = y_base - h
    return (f'<path d="M{x:.1f},{y_base:.1f} v{-(h - r):.1f} a{r},{r} 0 0 1 {r},{-r} h{w - 2 * r:.1f} '
            f'a{r},{r} 0 0 1 {r},{r} v{h - r:.1f} z" fill="{fill}"/>')


def pill(x, y, w, h, fill, r=4):
    """Floating bar with both ends rounded (no baseline)."""
    return (f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" '
            f'rx="{min(r, w / 2):.1f}" fill="{fill}"/>')


def svg(width, height, title, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            f'viewBox="0 0 {width} {height}" role="img" aria-label="{esc(title)}" '
            f'font-family=\'{FONT}\'>\n<rect width="{width}" height="{height}" fill="{SURFACE}"/>\n'
            + "\n".join(body) + "\n</svg>\n")


def legend(x, y, entries):
    out = []
    for label, color in entries:
        out.append(f'<rect x="{x:.1f}" y="{y - 10:.1f}" width="12" height="12" rx="3" fill="{color}"/>')
        out.append(text(x + 18, y, label, 13, INK2))
        x += 18 + text_w(label, 13) + 22
    return out


# ---------- chart 1: time per volume ----------

def chart_time_per_volume(info, gamma_sec, control_sec, machine):
    cv_exact = gamma_sec["OpenCV: 4 calls, float intermediates"]
    cv_one = control_sec["OpenCV: 1 call"]
    groups = [
        ("Display pipeline: shift, window, gamma, 8-bit", cv_exact, [
            ("OpenCV, exact route (4 calls)", cv_exact, OPENCV, False),
            ("Our library: s | Lookup (16-bit table)",
             gamma_sec["ours: same op as a 16-bit table, s | Lookup"], OURS, True),
            ("Hand-written C++ loop, same table",
             gamma_sec["hand-written loop + table, uninitialized out"], REFERENCE, False),
            ("OpenCV, 8-bit first + cv::LUT (inexact)",
             gamma_sec["OpenCV: 8-bit first, then cv::LUT (lossy)"], INEXACT, False),
        ]),
        ("Control without the gamma step", cv_one, [
            ("OpenCV, one convertTo call", cv_one, OPENCV, False),
            ("Our library: s | Lookup (16-bit table)",
             control_sec["ours: same op as a 16-bit table, s | Lookup"], OURS, True),
        ]),
    ]
    W = 960
    x_label, x0, max_len = 40, 380, 380
    longest = max(ms for _, _, rows in groups for _, ms, _, _ in rows)
    scale = max_len / longest
    speedup = cv_exact / gamma_sec["ours: same op as a 16-bit table, s | Lookup"]

    title = f"Our 16-bit table pipeline is {speedup:.0f}× faster than OpenCV’s exact route"
    body = [text(24, 40, title, 20, INK, 600),
            text(24, 64, f"Real T1-weighted brain scan, {info['voxels']} voxels · {machine}, "
                         f"{info['threads']} thread · median of {info['runs']} runs · "
                         f"time per volume, shorter is better", 14, INK2)]
    body += legend(24, 98, [("Our library", OURS), ("Hand-written loop (reference)", REFERENCE),
                            ("OpenCV", OPENCV), ("OpenCV, inexact output", INEXACT)])
    y = 136
    for gi, (gtitle, baseline_ms, rows) in enumerate(groups):
        if gi:
            y += 18
        body.append(text(24, y + 16, gtitle, 15, INK, 600))
        y += 30
        top = y
        for label, ms, color, is_ours in rows:
            length = ms * scale
            body.append(text(x_label, y + 22, label, 14, INK))
            body.append(bar_from_baseline(x0, y + 7, length, 20, color))
            value = f"{ms:.2f} ms"
            vx = x0 + length + 8
            body.append(text(vx, y + 22, value, 14, INK, 600 if is_ours else 400))
            if is_ours:
                r = baseline_ms / ms
                note = (f"{r:.1f}× faster than OpenCV’s exact route" if r >= 1
                        else f"{1 / r:.1f}× slower than OpenCV")
                body.append(text(vx + text_w(value, 14) + 14, y + 22, note, 13, INK2))
            y += 34
        body.append(f'<line x1="{x0}" y1="{top + 2}" x2="{x0}" y2="{y}" stroke="{AXIS}" stroke-width="1"/>')
    per_voxel = gamma_sec["ours: s | (Brightness | WindowGamma)"]
    per_voxel_lin = control_sec["ours: s | (Brightness | WindowLinear)"]
    y += 22
    body.append(text(24, y, f"Not drawn: without the table, our fused pipeline computes pow for every voxel "
                            f"and takes {per_voxel:.1f} ms ({per_voxel_lin:.1f} ms without gamma).", 13, INK2))
    return svg(W, int(y + 22), title, body)


# ---------- chart 2: where the time goes ----------

def chart_time_breakdown(info, volume_sec, machine):
    calls = info["per_call"]
    cv_total = sum(calls.values())
    ours_total = volume_sec["ours: volume | Lookup"]
    table = info["table_ms"]
    groups = [
        (f"OpenCV exact route: {cv_total:.1f} ms",
         [(name, ms, EMPHASIS if name.startswith("pow") else OPENCV) for name, ms in calls.items()]),
        (f"Our library: {ours_total:.1f} ms",
         [("Build the 65,536-entry table", table, OURS), ("Lookup pass over all voxels", ours_total - table, OURS)]),
    ]
    W = 960
    x_label, x0, x1 = 40, 300, 880
    axis_max = 2 * math.ceil(max(cv_total, ours_total) / 2)
    scale = (x1 - x0) / axis_max
    pow_ms = calls["pow (gamma)"]
    share = pow_ms / cv_total

    title = f"cv::pow is {share:.0%} of OpenCV’s time; our table evaluates it only 65,536 times"
    body = [text(24, 40, title, 20, INK, 600),
            text(24, 64, f"Whole volume as one image ({info['voxels']} voxels) · {machine}, {info['threads']} thread · "
                         f"steps run one after another, each drawn where it starts and ends", 14, INK2),
            text(24, 84, "OpenCV’s calls were timed one at a time; our lookup pass is the end-to-end time "
                         "minus the table build.", 14, INK2)]
    body += legend(24, 116, [("Our library", OURS), ("OpenCV", OPENCV), ("OpenCV’s pow step", EMPHASIS)])
    y = 152
    rows_svg, plot_top = [], y
    for gi, (gtitle, steps) in enumerate(groups):
        if gi:
            y += 14
        rows_svg.append(text(24, y + 16, gtitle, 15, INK, 600))
        y += 28
        start = 0.0
        for name, ms, color in steps:
            bx, bw = x0 + start * scale, ms * scale
            rows_svg.append(text(x_label, y + 22, name, 14, INK))
            rows_svg.append(pill(bx, y + 7, max(bw, 2), 20, color))
            label = f"{ms:.2f} ms" + (f" ({ms / cv_total:.0%} of OpenCV’s time)" if color == EMPHASIS else "")
            if bw > text_w(label, 13) + 20:
                ink = INK if color == EMPHASIS else SURFACE  # dark text on orange (it is under 3:1 with white)
                rows_svg.append(text(bx + 10, y + 21.5, label, 13, ink, 600))
            else:
                rows_svg.append(text(bx + bw + 8, y + 22, label, 13, INK))
            start += ms
            y += 34
    plot_bottom = y + 4
    grid = []
    for t in range(0, axis_max + 1, 2):
        gx = x0 + t * scale
        grid.append(f'<line x1="{gx:.1f}" y1="{plot_top}" x2="{gx:.1f}" y2="{plot_bottom}" '
                    f'stroke="{AXIS if t == 0 else GRID}" stroke-width="1"/>')
        grid.append(text(gx, plot_bottom + 18, f"{t} ms", 12, INK2, anchor="middle"))
    body += grid + rows_svg
    return svg(W, int(plot_bottom + 36), title, body)


# ---------- chart 3: error of the 8-bit shortcut ----------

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


def chart_shortcut_error(info, data_base, x_max=100):
    meta = Path(data_base + ".txt").read_text().split()
    head_min = int(meta[6])
    vol = np.fromfile(data_base + ".u16", dtype="<u2")
    err = shortcut_error(info["shift"], info["lo"], info["hi"], info["gamma"])
    counts = np.bincount(vol, minlength=65536)
    big = [int(i) for i in np.nonzero(err > 1)[0] if counts[i] > 0]
    big_share = counts[big].sum() / vol.size
    background_share = (vol < head_min).mean()
    assert max(big) < head_min and err[x_max + 1:].max() <= 1, "chart assumes errors over 1 sit below the head threshold"

    W, H = 960, 500
    left, right, top, bottom = 96, 924, 156, 400
    slot = (right - left) / (x_max + 1)
    y_max = 2 * math.ceil((int(err[: x_max + 1].max()) + 1) / 2)
    ys = (bottom - top) / y_max
    xh = left + head_min * slot

    title = (f"OpenCV’s 8-bit shortcut is off by up to {int(err.max())} gray levels, "
             f"only in background noise")
    body = [text(24, 40, title, 20, INK, 600),
            text(24, 64, f"Real T1 scan, window [{info['lo']}, {info['hi']}], gamma {info['gamma']} · error of each raw "
                         f"intensity against the exact 16-bit result", 14, INK2),
            text(24, 84, f"Errors over 1 level hit only raw values {', '.join(map(str, big))}: "
                         f"{big_share:.1%} of voxels, all outside the head. Errors of 1 are rounding.", 14, INK2)]
    body += legend(24, 116, [("Off by more than 1 level", EMPHASIS), ("Off by 1 (rounding)", OPENCV)])
    body.append(f'<rect x="{left}" y="{top}" width="{xh - left:.1f}" height="{bottom - top}" fill="{BAND}"/>')
    for t in range(0, y_max + 1, 2):
        gy = bottom - t * ys
        if t:
            body.append(f'<line x1="{left}" y1="{gy:.1f}" x2="{right}" y2="{gy:.1f}" stroke="{GRID}" stroke-width="1"/>')
        body.append(text(left - 10, gy + 4, str(t), 12, INK2, anchor="end"))
    body.append(text(left + 8, top + 20, f"Background (raw < {head_min})", 13, INK, 600))
    body.append(text(left + 8, top + 38, f"{background_share:.1%} of voxels", 13, INK2))
    body.append(text(xh + 10, top + 20, f"Inside the head (raw ≥ {head_min})", 13, INK, 600))
    body.append(text(xh + 10, top + 38, f"{1 - background_share:.1%} of voxels, never off by more than 1 level",
                     13, INK2))
    body.append(f'<line x1="{xh:.1f}" y1="{top}" x2="{xh:.1f}" y2="{bottom}" stroke="{AXIS}" stroke-width="1"/>')
    col_w = slot - 2
    for raw in range(x_max + 1):
        e = int(err[raw])
        if e == 0:
            continue
        cx = left + raw * slot + 1
        color = EMPHASIS if e > 1 else OPENCV
        body.append(column_from_baseline(cx, bottom, col_w, e * ys, color))
        if e > 1:
            body.append(text(cx + col_w / 2 + 4, bottom - e * ys - 6, f"{e} at raw {raw}", 12, INK, 600))
    body.append(f'<line x1="{left}" y1="{bottom}" x2="{right}" y2="{bottom}" stroke="{AXIS}" stroke-width="1"/>')
    for t in range(0, x_max + 1, 20):
        body.append(text(left + (t + 0.5) * slot, bottom + 20, str(t), 12, INK2, anchor="middle"))
    body.append(text((left + right) / 2, bottom + 44, "Raw scanner intensity", 13, INK2, anchor="middle"))
    body.append(text(30, (top + bottom) / 2, "Error (gray levels)", 13, INK2, anchor="middle",
                     extra=f'transform="rotate(-90 30 {(top + bottom) / 2:.1f})"'))
    body.append(text(24, H - 14, f"Raw values above {x_max} are not drawn; there the error is at most 1 level.",
                     13, INK2))
    return svg(W, H, title, body)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--timings", required=True)
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--machine", default="Apple M1 Pro")
    ap.add_argument("--chrome")
    args = ap.parse_args()

    info, gamma_sec, volume_sec, control_sec = parse_timings(args.timings)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    charts = {
        "chart_time_per_volume": chart_time_per_volume(info, gamma_sec, control_sec, args.machine),
        "chart_time_breakdown": chart_time_breakdown(info, volume_sec, args.machine),
        "chart_shortcut_error": chart_shortcut_error(info, args.data),
    }
    for name, content in charts.items():
        path = out / f"{name}.svg"
        path.write_text(content, encoding="utf-8")
        print("wrote", path)
        if args.chrome:
            w, h = re.search(r'width="(\d+)" height="(\d+)"', content).groups()
            png = out / f"{name}.png"
            subprocess.run([args.chrome, "--headless", "--disable-gpu", "--hide-scrollbars",
                            "--force-device-scale-factor=2", f"--window-size={w},{h}",
                            f"--screenshot={png.resolve()}", path.resolve().as_uri()],
                           check=True, capture_output=True)
            print("wrote", png)


if __name__ == "__main__":
    main()
