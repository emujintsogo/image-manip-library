# Image Manipulation Library

Final project for COMS4995W-002 Design using C++, Fall 2026.

## Project Structure

```text
.
├── assets/        # Sample input/output images for demos
├── benchmarks/    # Google Benchmark suite, neuro benchmark, and reproducibility scripts
├── cmake/         # Compiler warnings, sanitizers, and static analyzer modules
├── docs/          # Tutorial, reference manual, and design document
├── examples/      # Runnable example and demo executables
├── external/      # Vendored third-party headers (stb_image)
├── include/       # Public C++20 headers (namespace img)
├── src/           # Library implementation
├── tests/         # GoogleTest unit test suite
├── CMakeLists.txt
└── README.md
```

## Build

Requirements: a C++20 compiler and CMake 3.20 or later.

```bash
cmake -S . -B build
cmake --build build
```

For a project linking this repository as a CMake subdirectory:

```cmake
target_link_libraries(your_target PRIVATE image-manip)
```

## Tests

```bash
ctest --test-dir build --output-on-failure
```

## Reproducing Benchmarks

Build the 3-tier benchmark suite in Release mode:

```bash
cmake -S . -B build-bench \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF \
  -DIMAGE_MANIP_BUILD_BENCHMARKS=ON \
  -DIMAGE_MANIP_FETCH_CIMG=ON
cmake --build build-bench --parallel --target bench_image
```

Run the 10-process × 10-interleaved-repetition protocol and generate 95% confidence-interval summaries and plots:

```bash
./benchmarks/scripts/run_multi_bench.sh ./build-bench/bench_image results/multi-run
uv run benchmarks/scripts/analyze_multi_run.py --dir results/multi-run
```

See [benchmarks/README.md](benchmarks/README.md) for host requirements, statistical definitions, and output directory layout.

## Documentation

- [Tutorial](docs/tutorial.md) - loading, editing, transforms, views, and pipelines
- [Manual](docs/manual.md) - public headers, types, concepts, filters, and exceptions
- [Design](docs/design.md) - design decisions