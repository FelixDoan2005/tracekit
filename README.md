# Tracekit

[![CI](https://github.com/FelixDoan2005/tracekit/actions/workflows/ci.yml/badge.svg)](https://github.com/FelixDoan2005/tracekit/actions/workflows/ci.yml)

A lightweight, header-only C++20 instrumentation profiler with no runtime dependencies.

Tracekit records timed scopes in your code and exports them as Chrome Trace JSON, which you can inspect in [Perfetto](https://ui.perfetto.dev).

> **Status:** early development. The project structure is in place; profiling functionality is not implemented yet.

## Requirements

- A C++20 compiler (GCC, Clang or MSVC)
- CMake 3.21 or newer

## Integration

Tracekit is a single CMake `INTERFACE` target, `tracekit::tracekit`. Use whichever of these suits your project.

**`add_subdirectory`** (vendored copy or git submodule):

```cmake
add_subdirectory(external/tracekit)
target_link_libraries(my_app PRIVATE tracekit::tracekit)
```

**`FetchContent`:**

```cmake
include(FetchContent)
FetchContent_Declare(tracekit
    GIT_REPOSITORY https://github.com/FelixDoan2005/tracekit.git
    GIT_TAG        main
)
FetchContent_MakeAvailable(tracekit)
target_link_libraries(my_app PRIVATE tracekit::tracekit)
```

**`find_package`** (after installing Tracekit):

```cmake
find_package(tracekit REQUIRED)
target_link_libraries(my_app PRIVATE tracekit::tracekit)
```

Then include the header:

```cpp
#include <tracekit/tracekit.hpp>
```

## Building

```sh
cmake -S . -B build
cmake --build build
```

To run the tests (GoogleTest is downloaded automatically at configure time):

```sh
ctest --test-dir build -C Debug --output-on-failure
```

Code is formatted with clang-format and checked with clang-tidy (see `.clang-format` and `.clang-tidy`); CI enforces both.

To install:

```sh
cmake --install build --prefix <install-dir>
```

### Options

| Option                      | Default        | Description              |
|-----------------------------|----------------|--------------------------|
| `TRACEKIT_BUILD_TESTS`      | top-level only | Build the tests          |
| `TRACEKIT_BUILD_BENCHMARKS` | top-level only | Build the benchmarks     |
| `TRACEKIT_BUILD_EXAMPLES`   | top-level only | Build the examples       |
| `TRACEKIT_INSTALL`          | top-level only | Generate install rules   |

"Top-level only" means the option is on when Tracekit is built on its own and off when it is pulled into another project, so consumers do not build Tracekit's tests or examples.

## Licence

MIT. See [LICENSE](LICENSE).
