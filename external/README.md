# Vendored Third-Party Headers

This directory contains single-header C libraries vendored into the repository so the core library builds offline with zero network dependencies. They are included as `SYSTEM PRIVATE` in `CMakeLists.txt` to keep C symbols out of public headers and suppress compiler warnings on third-party code.

## `stb`

- **Source:** https://github.com/nothings/stb
- **Files & Versions:**
  - `stb_image.h` — v2.34
  - `stb_image_write.h` — v1.19
- **License:** Dual-licensed under the MIT License or Public Domain (Unlicense).
