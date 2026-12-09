#pragma once

#include <array>
#include <chrono>
#include <cmath>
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

// The tick length is kept as a whole number: nanoseconds per tick times 2^32.
inline constexpr unsigned shift = 32;
inline constexpr double two_to_the_32 = 4294967296.0;
inline constexpr std::uint64_t lower_32_bits = 0xFFFFFFFF;

// STEP 1: DECIDE ONCE WHICH CLOCK TO USE

// Returns the tick length as a whole number, or 0 to mean "use steady_clock".
[[nodiscard]] inline std::uint64_t work_out_multiplier()
{
    // The counter must tick at a constant rate.
    if (!has_invariant_tsc()) {
        return 0;
    }

    // A tick of 1 ns or more would overflow in ticks_to_ns.
    const double ns_per_tick = measure_ns_per_tick();
    if (ns_per_tick <= 0.0 || ns_per_tick >= 1.0) {
        return 0;
    }

    // For example, 0.4006 ns becomes 0.4006 * 2^32 = 1,720,746,836.
    return static_cast<std::uint64_t>(std::llround(ns_per_tick * two_to_the_32));
}

// Works out the multiplier on the first call only, then reuses it.
[[nodiscard]] inline std::uint64_t timestamp_multiplier()
{
    static const std::uint64_t multiplier = work_out_multiplier();
    return multiplier;
}

// STEP 2: TURN TICKS INTO NANOSECONDS

// Works out ticks * multiplier / 2^32.
// The ticks are split into two halves, so no multiplication overflows 64 bits.
[[nodiscard]] inline std::uint64_t ticks_to_ns(std::uint64_t ticks,
                                               std::uint64_t multiplier) noexcept
{
    const std::uint64_t big_part = ticks >> shift;
    const std::uint64_t small_part = ticks & lower_32_bits;
    return (big_part * multiplier) + ((small_part * multiplier) >> shift);
}
#endif

// STEP 3: READ THE TIME

// Returns nanoseconds since the clock's unspecified epoch.
[[nodiscard]] inline std::int64_t now_ns() noexcept
{
#ifdef TRACEKIT_X86_64
    // Fast path: read the processor's counter and convert it.
    const std::uint64_t multiplier = timestamp_multiplier();
    if (multiplier != 0) {
        return static_cast<std::int64_t>(ticks_to_ns(__rdtsc(), multiplier));
    }
#endif
    // Fallback: the standard clock, as before.
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch())
        .count();
}

// Like now_ns, but first waits for all earlier work to finish.
// Used for the end of a scope, so the processor cannot read the time before the work is done.
[[nodiscard]] inline std::int64_t now_ns_after_work() noexcept
{
#ifdef TRACEKIT_X86_64
    const std::uint64_t multiplier = timestamp_multiplier();
    if (multiplier != 0) {
        // The fence makes earlier instructions finish before the counter is read.
        _mm_lfence();
        return static_cast<std::int64_t>(ticks_to_ns(__rdtsc(), multiplier));
    }
#endif
    return now_ns();
}

} // namespace tracekit::detail