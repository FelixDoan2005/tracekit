# Performance analysis

The cost of Tracekit's recording path, and what each optimisation changed.

## How it was measured

Intel i5-1335U, Windows 11, clang-cl 19.1.5 Release, plugged in, other applications closed.

```powershell
cmake -S . -B build/clang -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DTRACEKIT_BUILD_TESTS=OFF
cmake --build build/clang --target tracekit_benchmark
.\build\clang\benchmarks\tracekit_benchmark.exe --pin
```

Each test runs 9 times and reports the median. The tables give the median of 5 such runs.

`--pin` places one thread on each physical core, performance cores first.
Its CPU numbers suit the i5-1335U only, so leave it out on other machines. (Later implementation is to check each computers CPU and pin it accordingly)

Each "Before" was timed with the same benchmark, with the two programs run in turn.
Times are nanoseconds per iteration, as seen by one thread.

## 1. Removing the lock

"Before" is commit `1671db8`.

| Test | Threads | Before | After | Faster by |
|---|---|---|---|---|
| Empty loop | 1 / 8 | 0.1 / 0.2 | 0.1 / 0.2 | N/A |
| Two clock reads | 1 / 8 | 30.7 / 62.7 | 30.6 / 58.7 | N/A |
| Record one event | 1 | 15.0 | 2.2 | 6.8× |
| | 2 | 15.4 | 2.9 | 5.3× |
| | 4 | 27.0 | 5.0 | 5.4× |
| | 8 | 51.8 | 7.3 | 7.1× |
| Whole scope | 1 | 49.6 | 37.9 | 1.3× |
| | 2 | 55.1 | 38.1 | 1.4× |
| | 4 | 93.8 | 57.6 | 1.6× |
| | 8 | 120.0 | 66.6 | 1.8× |

The empty loop and clock reads don't record, so they show the comparison is fair.
A scope gains less because its two clock reads are unchanged.

Recording no longer takes a lock.
Before, it called `_Mtx_lock` and `_Mtx_unlock`. Now its x64 assembly has no calls and no `lock` prefix.
Two `static_assert`s check that the atomics are always lock-free.

Each thread's buffer is also aligned to 64 bytes, so threads never write to the same cache line.
On 8 threads this took a scope from 77.7 to 61.0 ns, with no change on 1 or 2 threads.
Section 3 confirms this was false sharing.

## 2. Reading the processor's timestamp counter

After removing the lock, the two clock reads were most of a scope's cost.
`steady_clock` on Windows also only updates every 100 ns, so very short scopes were often recorded as 0 ns.

Scopes are now timed with the processor's timestamp counter, when `cpuid` says it runs at a constant rate.
It is calibrated once against `steady_clock`, and other processors keep using `steady_clock`.
The end of a scope waits for the scope's work to finish (`lfence`) before reading the time.

"Before" is commit `2d12507`.

| Test | Threads | Before | After | Faster by |
|---|---|---|---|---|
| Empty loop | 1 / 8 | 0.1 / 0.2 | 0.1 / 0.2 | N/A |
| Record one event | 1 / 8 | 2.0 / 7.2 | 2.1 / 7.2 | N/A |
| Two clock reads | 1 | 30.7 | 16.4 | 1.9× |
| | 2 | 30.8 | 16.5 | 1.9× |
| | 4 | 48.3 | 21.1 | 2.3× |
| | 8 | 58.8 | 22.7 | 2.6× |
| Whole scope | 1 | 37.3 | 27.4 | 1.4× |
| | 2 | 37.6 | 27.7 | 1.4× |
| | 4 | 57.7 | 36.4 | 1.6× |
| | 8 | 66.5 | 38.9 | 1.7× |

| Accuracy | Before | After |
|---|---|---|
| Very short scopes recorded as 0 ns (100,000 scopes, 3 runs) | 76% to 80% | 0% |
| Clock resolution | 100 ns | about 0.4 ns |

Without the fence, a known piece of work was measured as about 11 ns, too short for the work it does.
With the fence on the end read only, it measured about 54 ns, the same as fencing both reads.

The old clock got slower with more threads and the new one barely changed. The cause was not investigated.

## 3. Confirming false sharing

Section 1 aligned each thread's buffer to 64 bytes. This section checks that the slowdown it fixed was really false sharing.
No code changed. Each test removed `alignas(64)` from a copy of the headers and compared it with the real ones.

**Where the buffers land.** Each test started 8 threads and printed where their buffers were in memory, 20 times.

| | Runs where one thread's count shared a cache line with another thread's buffer |
|---|---|
| Without `alignas(64)` | 9 of 20 |
| With `alignas(64)` | 0 of 20 |

Without alignment each buffer is 56 bytes, and the allocator often placed them 80 bytes apart.
Where they land changes from run to run, which is why the unaligned benchmark jumped between fast and slow.

**A controlled test.** Two threads, on the two performance cores, recorded into two buffers placed side by side.
Intel VTune 2026.7 counted hardware events while it ran.

| | Without `alignas(64)` | With `alignas(64)` |
|---|---|---|
| Time per record | 3.3 ns | 1.5 ns |
| Instructions | 10.05 billion | 10.04 billion |
| Reference cycles (performance cores) | 2.72 billion | 1.53 billion |
| Loads of a line another core had modified (`MEM_LOAD_L3_HIT_RETIRED.XSNP_FWD`) | about 800,000 | 0 |

Both did the same work, but the unaligned version needed about 1.8 times the cycles.
Only the unaligned version read cache lines modified by the other core, which is false sharing.

VTune samples events, so the 800,000 is an estimate from 40 samples.
The write side (`OCR.DEMAND_RFO.L3_HIT.SNOOP_HITM`) was requested but not reported, so only reads were counted.
The counted reads alone don't account for all the extra time.

## llvm-mca

`make mca` writes reports to `build/mca/` (needs `clang-cl` and `llvm-mca` on `PATH`).
Recording has no calls, so llvm-mca can estimate it: about 5.2 cycles per event.
The clock and scope paths still contain calls, so their reports are not real costs.

## Limits

- One laptop and one compiler. 4 and 8 threads include efficiency cores.
- Only time per thread is reported, up to 8 threads.
- Memory use was not measured. Cache behaviour was measured only for false sharing (section 3).
- The hardware counters were read with two threads on the performance cores only.
- The timestamp counter is used on x86-64 only. ARM, including Apple Silicon, still uses `steady_clock`.
