"""Convert a NIfTI T1w scan into raw 16-bit axial slices for bench_neuro.

usage: python nifti_to_raw.py <scan.nii.gz> <out_base>
writes <out_base>.u16 (little-endian uint16, Z slices of Y rows of X voxels)
and <out_base>.txt ("W H D SHIFT LO HI HEADMIN", read by the benchmark)
"""

import sys

import nibabel as nib
import numpy as np

src, out_base = sys.argv[1], sys.argv[2]

img = nib.load(src)
print("file:", src)
print("  stored shape", img.shape, "dtype", img.get_data_dtype(),
      "voxel size (mm)", tuple(round(float(z), 3) for z in img.header.get_zooms()[:3]),
      "axes", "".join(nib.aff2axcodes(img.affine)))

img = nib.as_closest_canonical(img)  # reorder/flip axes to RAS+
vol = np.asarray(img.dataobj)
print("  canonical shape", img.shape, "axes", "".join(nib.aff2axcodes(img.affine)),
      "| values", vol.dtype, "min", vol.min(), "max", vol.max())

negatives = int((vol < 0).sum())
vol = np.clip(np.rint(vol), 0, 65535).astype("<u2")  # scanner units kept as they are

# crude head mask: anything above 10% of a robust maximum
robust_max = float(np.percentile(vol[vol > 0], 99.5))
head_min = int(round(0.10 * robust_max))
head = vol >= head_min
hi_raw = int(round(float(np.percentile(vol[head], 99.5))))

# display settings, in the units the window sees (after the shift)
shift = max(1, int(round(0.01 * hi_raw)))  # brighten by 1% of the window
lo = shift                                   # background (raw 0) lands at black
hi = shift + hi_raw

slices = np.ascontiguousarray(vol.transpose(2, 1, 0))  # (Z, Y, X)
depth, height, width = slices.shape
slices.tofile(out_base + ".u16")
with open(out_base + ".txt", "w") as f:
    f.write(f"{width} {height} {depth} {shift} {lo} {hi} {head_min}\n")

print(f"  negatives clipped: {negatives}; head voxels: {head.mean() * 100:.1f}% (raw >= {head_min})")
print(f"  axial slices: {depth} of {width}x{height}; shift {shift}, window [{lo}, {hi}] after shift")
print("  wrote", out_base + ".u16", "and", out_base + ".txt")
