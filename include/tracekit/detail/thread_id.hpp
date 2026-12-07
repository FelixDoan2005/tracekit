#pragma once

#include <atomic>
#include <cstdint>

namespace tracekit::detail {

// A small number for the calling thread: 1 for the first thread that asks, then 2, 3...
[[nodiscard]] inline std::uint32_t current_thread_id() noexcept
{
    static std::atomic<std::uint32_t> next{1};    // shared by all threads
    thread_local const std::uint32_t id = next++; // one per thread, set once
    return id;
}

} // namespace tracekit::detail
