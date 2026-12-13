# Neuroimaging benchmark (#46)

Times a 16-bit brain MRI display pipeline (intensity shift → window/level → gamma → 8-bit) in this library and in OpenCV, and checks every output voxel against a double-precision reference.

## Reproduce everything

Needs CMake, a C++20 compiler, OpenCV, zlib, and Python 3.12 or newer.

```bash
python3 -m venv .venv
.venv/bin/pip install -r benchmarks/neuro/requirements.txt
.venv/bin/python benchmarks/neuro/reproduce.py
```

This downloads the scan and checks its SHA-256, builds in Release, runs the benchmark in 10 separate processes, and draws the charts. `results/sub-01/` then holds each run, the medians (`timings.txt`), how much each time varied (`spread.txt`), and the machine, compiler, versions, and commit (`environment.txt`).

`bench_neuro` exits with an error if a result that should be exact isn't. The times depend on the machine, so compare the ratios. For reference, on an Apple M1 Pro (Apple clang 16, `-O3`, OpenCV 5.1.0, 1 thread), whole scan, slice by slice, lowest to highest of 10 processes:

| Shift → window → gamma → 8-bit | Median | Range |
| --- | --- | --- |
| OpenCV, 4 calls | 14.1 ms | 14.0–14.2 ms |
| OpenCV, same 16-bit table (`cv::LUT`, OpenCV 5) | 2.2 ms | 2.2–2.3 ms |
| This library, 16-bit table | 2.3 ms | 2.3–2.5 ms |

It then does the same for the proofs of concept below, in `results/poc/`.

The rest of this page is the same thing step by step.

## Proofs of concept

`poc/` holds the code behind the presentation's fixes and next steps. It isn't part of the library.

| Program | What it shows |
| --- | --- |
| `poc_fixes` | A 256-entry table gives the same result as `img::Brightness`, about 6× faster. One-pass versions of `img::Flip` give the same result but aren't faster. |
| `poc_volume` | Reads a `.nii.gz` scan in C++ into one 3D buffer. Axial, coronal and sagittal slices are views into it, and the display window is picked from the histogram, as `nifti_to_raw.py` does. |
| `pipeline_example` | Runs point ops and an image filter on the test photo, for the pipeline figure. |

The NIfTI reader only takes one unscaled int16 volume, and doesn't read the orientation: it assumes right-anterior-superior, which the sub-01 scan is.

## Tests

`tests/test_neuro_display.cpp` checks the display pipeline for all 65,536 possible voxel values, and that the synthetic head is the same on every platform. `tests/test_neuro_poc.cpp` and `tests/test_neuro_nifti.cpp` cover the proofs of concept. None of them needs OpenCV or the scan, so they run with the other unit tests. `tests/test_neuro_memory.cpp` checks the memory use below; its comparison with OpenCV is only built when the benchmarks are too. To only check the benchmark's output, including OpenCV's, run `bench_neuro --reps 1`.

## Memory

What each route allocates on top of its 8-bit output, for a scan the size of sub-01 (160 × 192 × 192):

| Shift → window → gamma → 8-bit | Slice by slice | Whole volume |
| --- | --- | --- |
| OpenCV, 4 calls | 122,880 bytes (one slice of floats, reused) | 23,592,960 bytes (a float per voxel) |
| OpenCV, same 16-bit table (`cv::LUT`, OpenCV 5) | 65,536 bytes | 65,536 bytes |
| This library, 16-bit table | 65,536 bytes | 65,536 bytes |

The table has one byte for each possible 16-bit voxel, so its size doesn't depend on the image. To run the check, including OpenCV:

```bash
cmake -S . -B build-memory -DIMAGE_MANIP_BUILD_BENCHMARKS=ON
cmake --build build-memory --target test_neuro_memory
./build-memory/test_neuro_memory
```

## Data

The T1-weighted scan of subject `sub-01` from OpenNeuro [ds000001](https://openneuro.org/datasets/ds000001) (CC0, de-identified). The Python scripts need the packages in `requirements.txt`.

```bash
mkdir -p benchmarks/neuro/data
curl -sSL -o benchmarks/neuro/data/sub-01_T1w.nii.gz \
    https://s3.amazonaws.com/openneuro.org/ds000001/sub-01/anat/sub-01_T1w.nii.gz
python3 benchmarks/neuro/nifti_to_raw.py benchmarks/neuro/data/sub-01_T1w.nii.gz \
    benchmarks/neuro/data/sub-01_T1w
```

`data/` and `results/` are ignored by git.

## Build and run

Needs OpenCV (only the core module is used). Build in Release: `bench_neuro` refuses to time a Debug build unless given `--allow-debug`.

```bash
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    -DIMAGE_MANIP_BUILD_BENCHMARKS=ON
cmake --build build-bench --target bench_neuro

mkdir -p benchmarks/neuro/results/sub-01
./build-bench/bench_neuro --data benchmarks/neuro/data/sub-01_T1w \
    --png benchmarks/neuro/results/sub-01 | tee benchmarks/neuro/results/sub-01/timings.txt
```

Without `--data` it runs on a synthetic head phantom. OpenCV runs on 1 thread unless `default` is passed; this library is single-threaded. The output records the OpenCV version.

## Charts

```bash
python3 benchmarks/neuro/plot_neuro_charts.py \
    --timings benchmarks/neuro/results/sub-01/timings.txt \
    --data benchmarks/neuro/data/sub-01_T1w --out benchmarks/neuro/results/sub-01
```
