#pragma once

#include <chrono>
#include <cstdint>

namespace tracekit::detail {

// Monotonic clock, unaffected by wall-clock adjustments.
using Clock = std::chrono::steady_clock;

// Returns nanoseconds since the clock's unspecified epoch.
[[nodiscard]] inline std::int64_t now_ns() noexcept
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch())
        .count();
    // Convert the duration to nanoseconds and extract its integer value.
}

} // namespace tracekit::detail