# Tracekit

[![CI](https://github.com/FelixDoan2005/tracekit/actions/workflows/ci.yml/badge.svg)](https://github.com/FelixDoan2005/tracekit/actions/workflows/ci.yml)

A small C++20 profiler. You mark the parts of your code you care about, and Tracekit shows you on a timeline how long each one took.

It's header-only and uses nothing outside the standard library.

For example, here is a pretend game drawing three frames, where each frame updates the physics and then renders the scene:

![A trace of the example program in Perfetto, showing frames with nested physics and rendering work](docs/trace.png)

## Using it

Timing something takes one line. `TRACEKIT_FUNCTION` and `TRACEKIT_SCOPE` are macros that create the timer for you, and it stops by itself at the end of the block.

```cpp
#include <tracekit/tracekit.hpp>

void render()
{
    TRACEKIT_FUNCTION();            // times the whole function

    {
        TRACEKIT_SCOPE("shadows");  // times just this block
        // ...
    }
}

int main()
{
    render();
    tracekit::save_trace("trace.json");
}
```

Run your program, then open `trace.json` at [ui.perfetto.dev](https://ui.perfetto.dev). Nested scopes appear under each other, and each thread gets its own row.

`save_trace` returns `false` if the file couldn't be written.

With more than one thread, you can see what ran at the same time. Here the example's frames run alongside seven other threads, including audio, asset loading and AI:

![A trace with eight threads: game frames on the first and background jobs on the other seven](docs/trace-8threads.png)

### Turning it off

Define `TRACEKIT_DISABLED` and both macros expand to nothing, so you can leave them in your code. To turn it off for your whole program, add the last line below to your `CMakeLists.txt`, after the program is created:

```cmake
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE tracekit::tracekit)
target_compile_definitions(my_app PRIVATE TRACEKIT_DISABLED)  # turns Tracekit off
```

Remove that line to turn it back on.

## Adding it to your project

You need a C++20 compiler (GCC, Clang or MSVC) and CMake 3.21 or newer. The easiest way is `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(tracekit
    GIT_REPOSITORY https://github.com/FelixDoan2005/tracekit.git
    GIT_TAG        main
)
FetchContent_MakeAvailable(tracekit)
target_link_libraries(my_app PRIVATE tracekit::tracekit)
```

`add_subdirectory` and `find_package(tracekit REQUIRED)` (after `cmake --install`) work too.

## What it costs

A profiler that slows your program down too much gives you misleading results, so I measured it. This is the cost of one `TRACEKIT_SCOPE`, in nanoseconds:

| Threads | Before (one mutex per buffer) | Now | Faster by |
|---|---|---|---|
| 1 | 49.6 | 27.4 | 1.8× |
| 2 | 55.1 | 27.7 | 2.0× |
| 4 | 93.8 | 36.4 | 2.6× |
| 8 | 120.0 | 38.9 | 3.1× |

Two changes got it there:
- **Removing the lock.** Each thread already had its own buffer, but recording still locked a mutex. Now it doesn't.
- **Reading the CPU's timestamp counter** instead of `steady_clock`. This made reading the clock 1.9 to 2.6 times faster, and on Windows very short scopes are no longer recorded as 0 ns.

Measured on an Intel i5-1335U, Windows 11, clang-cl, Release build. The two columns come from separate measurement runs. Your numbers will differ. The full method, before/after tables and false-sharing evidence are in [docs/performance-analysis.md](docs/performance-analysis.md).

## Case study: Savekit

I used Tracekit on my save library, [Savekit](https://github.com/FelixDoan2005/savekit). One trace showed that reading files took 91% of the save and load time. See [docs/savekit-case-study.md](docs/savekit-case-study.md).

## How it works

- A macro creates a small timer object. It notes the time when created and records the result when it goes out of scope, so early returns and exceptions are covered.
- Each thread writes to its own fixed-size buffer, without locks, allocated on its first timed scope.
- On x86-64, times come from the CPU's timestamp counter, calibrated once against `steady_clock`. Other CPUs use `steady_clock`.
- Nesting isn't tracked while your program runs. Perfetto works it out from the timestamps.
- Saving combines all the buffers and writes them as Chrome Trace JSON.

## Limitations

- Each thread holds 262,144 events (about 8 MiB). After that, new events are dropped, and there's no public way to ask how many.
- There's no public way to clear the buffers and start a new capture while the program is running.
- Scope names are stored as pointers, not copied. Use string literals.
- A thread's first timed scope is slower, because it allocates the buffer.
- Very short, very frequent functions are poor things to time: the timer can cost more than the function.

## Working on Tracekit

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build -C Debug --output-on-failure
```

GoogleTest is downloaded automatically. `make check` runs formatting, tests and lint in one go.

CI builds and tests with GCC, Clang, MSVC and AppleClang, runs the tests under AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer, checks formatting and lint, and checks that an installed copy can be used from another project.

## About this project

I built Tracekit to practise C++, and because I like efficiency: finding bottlenecks and fixing them. I've since used it on my save library, Savekit, where it found the step taking 91% of the time. I plan to keep using it in future C++ projects where speed matters.

## Licence

MIT. See [LICENSE](LICENSE).
