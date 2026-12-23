# MADF for C++

This C++20 library reads and writes the [MADF format](../../README.md) on Windows, macOS and Linux. It has no external runtime dependencies and is distributed under the [MIT license](../../LICENSE).

## Build and test

Use CMake 3.24 or newer and a C++20 compiler. Run these commands from the repository root:

```sh
cmake -S impl/cpp -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

By default, the standalone build fetches Catch2 for the tests. Configure with `-DMADF_BUILD_TESTS=OFF` to build only the library without fetching Catch2.

## Use in a CMake project

For a local checkout, pass its implementation directory to `add_subdirectory`. With `FetchContent`, pin the repository to a Git revision and set `SOURCE_SUBDIR` to `impl/cpp`. Then link the `Madf` target:

```cmake
target_link_libraries(my_target PRIVATE Madf)
```

Tests are off by default when MADF is added as a dependency. Include [`MadfParser.h`](MadfParser.h) to read a tree of blocks and properties, [`MadfSerializer.h`](MadfSerializer.h) to write a tree, or [`MadfWriter.h`](MadfWriter.h) to write directly to a stream.
