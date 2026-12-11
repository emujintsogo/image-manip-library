# Image Manipulation Library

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

## Documentation

- [Tutorial](docs/tutorial.md) - loading, editing, transforms, views, and pipelines
- [Manual](docs/manual.md) - public headers, types, concepts, filters, and exceptions
- [Design](docs/design.md) - design decisions