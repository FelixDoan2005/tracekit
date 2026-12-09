#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <thread>

#if defined(_M_X64) || defined(__x86_64__)
#define TRACEKIT_X86_64 1
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#include <x86intrin.h>
#endif
#endif

namespace tracekit::detail {

#ifdef TRACEKIT_X86_64
// True if the processor's timestamp counter ticks at a constant rate.
// The processor reports this through cpuid.
[[nodiscard]] inline bool has_invariant_tsc() noexcept
{
    // cpuid leaf numbers, and the bit in leaf 0x80000007 that means "invariant".
    constexpr unsigned highest_extended_leaf = 0x80000000;
    constexpr unsigned power_management_leaf = 0x80000007;
    constexpr unsigned invariant_bit = 1U << 8;

#if defined(_MSC_VER)
    std::array<int, 4> registers{};
    __cpuid(registers.data(), static_cast<int>(highest_extended_leaf));
    if (static_cast<unsigned>(registers[0]) < power_management_leaf) {
        return false;
    }
    __cpuid(registers.data(), static_cast<int>(power_management_leaf));
    return (static_cast<unsigned>(registers[3]) & invariant_bit) != 0;
#else
    unsigned eax = 0;
    unsigned ebx = 0;
    unsigned ecx = 0;
    unsigned edx = 0;
    if (__get_cpuid_max(highest_extended_leaf, nullptr) < power_management_leaf) {
        return false;
    }
    __cpuid(power_management_leaf, eax, ebx, ecx, edx);
    return (edx & invariant_bit) != 0;
#endif
}
#endif

// Monotonic clock, unaffected by wall-clock adjustments.
using Clock = std::chrono::steady_clock;

#ifdef TRACEKIT_X86_64
// Measures how many nanoseconds one tick of the timestamp counter lasts.
// It compares the counter with steady_clock over a short wait.
[[nodiscard]] inline double measure_ns_per_tick()
{
    // A longer wait makes the small errors in reading the clocks matter less.
    constexpr auto wait = std::chrono::milliseconds{10};

    const auto time_start = Clock::now();
    const std::uint64_t ticks_start = __rdtsc();
    std::this_thread::sleep_for(wait);
    const std::uint64_t ticks_end = __rdtsc();
    const auto time_end = Clock::now();

    // On the i5-1335U this is about 0.4 ns.
    const double nanoseconds =
        std::chrono::duration<double, std::nano>(time_end - time_start).count();
    return nanoseconds / static_cast<double>(ticks_end - ticks_start);
}
#endif

// Returns nanoseconds since the clock's unspecified epoch.
[[nodiscard]] inline std::int64_t now_ns() noexcept
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch())
        .count();
    // Convert the duration to nanoseconds and extract its integer value.
}

} // namespace tracekit::detail