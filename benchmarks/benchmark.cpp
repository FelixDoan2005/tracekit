// Run from the project root (Windows):
//   cmake --build build --config Release --target tracekit_benchmark
//   .\build\benchmarks\Release\tracekit_benchmark.exe
#include <tracekit/tracekit.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

namespace {

using tracekit::detail::global_buffer;
using tracekit::detail::now_ns;

// One event per iteration, so the buffer is exactly filled and nothing is dropped.
constexpr std::size_t total_iterations = tracekit::detail::default_capacity;
constexpr std::size_t repeats = 9;

// The work being timed: one write. volatile stops the compiler removing the loop.
void baseline(std::size_t iterations)
{
    volatile std::size_t sink = 0;
    for (std::size_t i = 0; i < iterations; ++i) {
        sink = i;
    }
}

void two_clock_reads(std::size_t iterations)
{
    volatile std::size_t sink = 0;
    volatile std::int64_t time = 0;
    for (std::size_t i = 0; i < iterations; ++i) {
        time = now_ns();
        sink = i;
        time = now_ns();
    }
}

void profiled(std::size_t iterations)
{
    volatile std::size_t sink = 0;
    for (std::size_t i = 0; i < iterations; ++i) {
        TRACEKIT_SCOPE("work");
        sink = i;
    }
}

// Splits the iterations between the threads and returns the nanoseconds one
// iteration takes, as seen by the thread running it.
double run_once(void (*work)(std::size_t), std::size_t thread_count)
{
    global_buffer().clear();

    // Threads wait for the signal, so that starting them and allocating their
    // buffers is not measured.
    std::atomic<bool> start{false};
    std::atomic<std::size_t> ready{0};
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < thread_count; ++i) {
        threads.emplace_back([&start, &ready, work, thread_count] {
            static_cast<void>(tracekit::detail::this_thread_buffer());
            ++ready;
            while (!start) {
            }
            work(total_iterations / thread_count);
        });
    }

    while (ready < thread_count) {
    }

    const auto begin = now_ns();
    start = true;
    for (std::thread& thread : threads) {
        thread.join();
    }
    const auto elapsed = static_cast<double>(now_ns() - begin);

    return elapsed * static_cast<double>(thread_count) / static_cast<double>(total_iterations);
}

// The median ignores the odd run disturbed by something else on the machine.
void report(const char* label, void (*work)(std::size_t), std::size_t thread_count)
{
    std::array<double, repeats> results{};
    for (double& result : results) {
        result = run_once(work, thread_count);
    }
    std::sort(results.begin(), results.end());
    std::printf("%-18s %zu thread(s): %8.1f ns per iteration\n", label, thread_count,
                results[repeats / 2]);
}

} // namespace

int main()
{
    for (const std::size_t thread_count : {1U, 2U, 4U, 8U}) {
        report("no profiling", baseline, thread_count);
        report("two clock reads", two_clock_reads, thread_count);
        report("TRACEKIT_SCOPE", profiled, thread_count);
        std::puts("");
    }
}
