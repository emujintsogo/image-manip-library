"""Draw the library comparison table for the neuroimaging background slide.

usage: python benchmarks/neuro/poc/plot_library_table.py --out benchmarks/neuro/results/poc

Each cell is checked against a source (see SOURCES); the img:: rows describe
this repo today and the poc_volume.cpp proof of concept. Needs matplotlib.
"""

import argparse
from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt  # noqa: E402

YES, PARTLY, NO = "#2f855a", "#d69e2e", "#a0aec0"
DPI = 160

COLUMNS = ["3D volumes", "voxel spacing", "reads NIfTI"]
# (row label, [(mark, color, note), ...])
ROWS = [
    ("OpenCV 5", [("~", PARTLY, "N-D arrays,\n2D image ops"), ("✗", NO, ""), ("✗", NO, "")]),
    ("Boost.GIL", [("✗", NO, "2D images"), ("✗", NO, ""), ("✗", NO, "")]),
    ("ITK", [("✓", YES, ""), ("✓", YES, "+ orientation"), ("✓", YES, "")]),
    ("img:: today", [("✗", NO, "2D images"), ("✗", NO, ""), ("✗", NO, "")]),
    ("img:: proof\nof concept", [("✓", YES, "strided views"), ("~", PARTLY, "no orientation\nyet"),
                                 ("~", PARTLY, "int16 only")]),
]

SOURCES = """\
OpenCV 5.1 headers (imgcodecs.hpp: imread formats); Boost.GIL 1.92 headers (image.hpp, io formats);
ITK ImageBase docs (spacing, origin, direction); repo code and benchmarks/neuro/poc"""


def draw(out):
    fig, ax = plt.subplots(figsize=(7.6, 5.0))
    ax.set_xlim(0, 4)
    ax.set_ylim(len(ROWS) + 0.9, 0)
    ax.axis("off")
    for col, name in enumerate(COLUMNS):
        ax.text(col + 1.5, 0.45, name, ha="center", va="center", fontsize=13, weight="bold")
    for row, (label, cells) in enumerate(ROWS):
        y = row + 1.35
        if label.startswith("img::"):
            ax.add_patch(plt.Rectangle((0, y - 0.5), 4, 1, color="#ebf4ff", zorder=0))
        ax.text(0.05, y, label, ha="left", va="center", fontsize=13)
        for col, (mark, color, note) in enumerate(cells):
            ax.text(col + 1.5, y - (0.12 if note else 0), mark, ha="center", va="center",
                    fontsize=22, color=color, weight="bold")
            if note:
                ax.text(col + 1.5, y + 0.3, note, ha="center", va="center", fontsize=9,
                        color="#4a5568", linespacing=1.0)
        ax.axhline(y + 0.5, color="#e2e8f0", linewidth=1)
    ax.axhline(0.85, color="#4a5568", linewidth=1.2)
    fig.tight_layout()
    path = out / "library_comparison.png"
    fig.savefig(path, dpi=DPI, bbox_inches="tight", facecolor="white")
    plt.close(fig)
    print("wrote", path)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", required=True, type=Path)
    draw(parser.parse_args().out)


if __name__ == "__main__":
    main()
