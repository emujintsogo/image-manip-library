# Neuroimaging benchmark (#46)

Times a 16-bit brain MRI display pipeline (intensity shift → window/level → gamma → 8-bit) in this library and in OpenCV, and checks every output voxel against a double-precision reference.

## Data

The T1-weighted scan of subject `sub-01` from OpenNeuro [ds000001](https://openneuro.org/datasets/ds000001) (CC0, de-identified). `nifti_to_raw.py` needs `nibabel` and `numpy`.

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
