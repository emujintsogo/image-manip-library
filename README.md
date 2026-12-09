# Image Manipulation Library
A C++20 image manipulation library for loading, processing, and transforming images.

Final project for COMS4995W-002 Design using C++, Fall 2026.

## Project Structure

```text
.
├── assets/        # Sample input/output images for demos
├── cmake/         # Compiler warnings, sanitizers, and static analyzer modules
├── examples/      # Runnable example and demo executables
├── external/      # Vendored third-party headers (stb_image)
├── include/       # Public C++20 headers (namespace img)
├── src/           # Library implementation
├── tests/         # GoogleTest unit test suite
├── CMakeLists.txt
└── README.md
```

## Requirements

- C++20 compatible compiler
- CMake 3.20 or later

## Build

Clone the repository:

```bash
git clone <repository-url>
cd image-manip
```

Configure the project:

```bash
cmake -S . -B build
```

Compile:

```bash
cmake --build build
```

## Running Tests

Build the project first:

```bash
cmake --build build
```

Run all tests:

```bash
cd build
ctest --output-on-failure
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for branch, pull request, commit, code style, and testing conventions.
