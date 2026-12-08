# Performance analysis: baseline

This is the cost of Tracekit's recording path before any optimisation.
Later changes are compared against these figures.

## How it was measured

| | |
|---|---|
| Processor | Intel i5-1335U (2 performance cores, 8 efficiency cores) |
| System | Windows 11 |
| Compiler | clang-cl 19.1.5, Release (`/O2 /Ob2 /DNDEBUG`), MSVC standard library |
| Conditions | Plugged in, other applications closed, threads pinned |

```powershell
cmake -S . -B build/clang -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DTRACEKIT_BUILD_TESTS=OFF
cmake --build build/clang --target tracekit_benchmark
.\build\clang\benchmarks\tracekit_benchmark.exe --pin
```

Each run shares 262,144 iterations between the threads, repeats each test 9 times and reports the median.
The program was run 5 times, and the table gives the median of those 5 results.

`--pin` places one thread on each physical core, performance cores first.
Its CPU numbers suit the i5-1335U only, so leave it out on other machines.

## Results

Nanoseconds per iteration, as seen by one thread.

| Test | 1 thread | 2 threads | 4 threads | 8 threads |
|---|---|---|---|---|
| Empty loop | 0.5 | 1.5 | 2.9 | 10.1 |
| Record one event | 14.8 | 16.5 | 27.0 | 64.6 |
| Two clock reads | 29.3 | 32.2 | 49.7 | 62.0 |
| Whole scope | 47.2 | 51.2 | 93.2 | 116.6 |

The figures include the loop itself, shown in the first row.

The 1 and 2 thread results were stable between runs.
For example, recording on 1 thread ranged from 14.5 to 14.8 ns.
The 4 and 8 thread results varied more, with recording on 8 threads ranging from 38.2 to 69.1 ns.
Those runs also use efficiency cores, so the rise is not due to Tracekit alone.

On 1 thread, the two clock reads are the largest part of a scope.

## Generated assembly

[tools/mca/kernels.cpp](../tools/mca/kernels.cpp) wraps each hot path in its own function, so it can be found in the assembly.

**Recording an event** locks the mutex, checks for room, copies 32 bytes, increments a counter and unlocks.
Locking and unlocking are calls into the standard library (`_Mtx_lock`, `_Mtx_unlock`).
Both calls are present in all three builds checked:

| Compiler | Target | Copy of the event |
|---|---|---|
| clang-cl 19.1.5 | x64 | Four `movups` |
| MSVC 14.44 | x64 | Four `movups` |
| clang-cl 19.1.5 | ARM64 | One `ldp` and one `stp` |

**Reading the clock** calls `_Query_perf_frequency` and `_Query_perf_counter`, then converts the result to nanoseconds.
The counter on this machine runs at 10 MHz, so the clock moves in steps of 100 ns.

**A whole scope**, with clang-cl on x64, calls the timer's constructor and destructor.
Neither was inlined into the wrapper.

## llvm-mca

llvm-mca estimates how a processor would execute a block of instructions, without running it.

```powershell
make mca
```

This needs `clang-cl` and `llvm-mca` on `PATH`.
Reports are written to `build/mca/`, modelling a Raptor Lake performance core.

It was of little use on the current code.
All three paths contain calls, which llvm-mca cannot see into, so their cycle counts are not real costs.
It also reads a block from top to bottom, so it can count instructions that a branch would skip.

## Limits

- The cost of the mutex has not been measured on its own. The assembly suggests it is a large part of recording, but that is not yet shown.
- Timings are for one laptop and one compiler. MSVC and ARM64 were compared by assembly only, not timed.
- Only the time per thread is reported, not total throughput, and only up to 8 threads.
- Cache behaviour was not measured.
