# Image Manipulation Library

A C++20 library for loading, storing, transforming, and processing pixel images.

Final project for COMS4995W-002 Design using C++, Fall 2026.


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