// Run from the project root (Windows):
//   cmake --build build --config Release --target tracekit_benchmark
//   .\build\benchmarks\Release\tracekit_benchmark.exe
// Add --pin to pin the threads to cores.
#include <tracekit/tracekit.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {

using tracekit::detail::global_buffer;
using tracekit::detail::now_ns;

// One event per iteration, so the buffer is exactly filled and nothing is dropped.
constexpr std::size_t total_iterations = tracekit::detail::default_capacity;
constexpr std::size_t repeats = 9;

// Fast cores first, one thread per physical core.
// These numbers are for the i5-1335U (will implement cpu core checker later with unique pinning
// based on it)
constexpr std::array<unsigned, 8> cpu_order{0, 2, 4, 5, 6, 7, 8, 9};

// Set by --pin.
bool pin_threads = false;

// Keeps the calling thread on one CPU.
void pin_this_thread(std::size_t thread_index)
{
#ifdef _WIN32
    const DWORD_PTR mask = DWORD_PTR{1} << cpu_order[thread_index];
    if (SetThreadAffinityMask(GetCurrentThread(), mask) == 0) {
        std::fprintf(stderr, "could not pin thread %zu\n", thread_index);
        std::exit(EXIT_FAILURE);
    }
#else
    static_cast<void>(thread_index);
#endif
}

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

// Saves a ready-made event every time round, so the clock is never read.
// This times record on its own.
void record_only(std::size_t iterations)
{
    const tracekit::detail::Event event{.name = "work",
                                        .start_ns = 0,
                                        .end_ns = 1,
                                        .thread_id = tracekit::detail::current_thread_id()};
    tracekit::detail::EventBuffer& buffer = tracekit::detail::this_thread_buffer();
    volatile std::size_t sink = 0;
    for (std::size_t i = 0; i < iterations; ++i) {
        buffer.record(event);
        sink = i;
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
double run_once(void (*work)(std::size_t), std::size_t thread_count,
                std::size_t events_per_iteration)
{
    global_buffer().clear();

    // Threads wait for the signal, so that starting them and allocating their
    // buffers is not measured.
    std::atomic<bool> start{false};
    std::atomic<std::size_t> ready{0};
    std::atomic<std::size_t> finished{0};
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < thread_count; ++i) {
        threads.emplace_back([&start, &ready, &finished, work, thread_count, i] {
            if (pin_threads) {
                pin_this_thread(i);
            }
            static_cast<void>(tracekit::detail::this_thread_buffer());
            ++ready;
            while (!start) {
                // Wait here for the start signal.
            }
            work(total_iterations / thread_count);
            ++finished;
        });
    }

    while (ready < thread_count) {
        // Wait here until every thread is ready.
    }

    const auto begin = now_ns();
    start = true;
    // The timer stops when the work is done, so thread exit is not measured.
    while (finished < thread_count) {
        // Wait here until every thread has finished its work.
    }
    const auto elapsed = static_cast<double>(now_ns() - begin);
    for (std::thread& thread : threads) {
        thread.join();
    }

    // Check the work really happened, after the timer has stopped.
    const std::size_t expected =
        total_iterations / thread_count * thread_count * events_per_iteration;
    const std::size_t saved = global_buffer().events().size();
    const std::size_t dropped = global_buffer().dropped();
    if (saved != expected || dropped != 0) {
        std::fprintf(stderr, "expected %zu events, saved %zu, dropped %zu\n", expected, saved,
                     dropped);
        std::exit(EXIT_FAILURE);
    }

    return elapsed * static_cast<double>(thread_count) / static_cast<double>(total_iterations);
}

// The median ignores the odd run disturbed by something else on the machine.
void report(const char* label, void (*work)(std::size_t), std::size_t thread_count,
            std::size_t events_per_iteration)
{
    std::array<double, repeats> results{};
    for (double& result : results) {
        result = run_once(work, thread_count, events_per_iteration);
    }
    std::sort(results.begin(), results.end());
    std::printf("%-18s %zu thread(s): %8.1f ns per iteration  (min %.1f, max %.1f)\n", label,
                thread_count, results[repeats / 2], results.front(), results.back());
}

} // namespace

int main(int argc, char** argv)
{
    pin_threads = argc > 1 && std::strcmp(argv[1], "--pin") == 0;
    std::printf("threads pinned: %s\n\n", pin_threads ? "yes" : "no");

    for (const std::size_t thread_count : {1U, 2U, 4U, 8U}) {
        report("no profiling", baseline, thread_count, 0);
        report("two clock reads", two_clock_reads, thread_count, 0);
        report("record only", record_only, thread_count, 1);
        report("TRACEKIT_SCOPE", profiled, thread_count, 1);
        std::puts("");
    }
}
