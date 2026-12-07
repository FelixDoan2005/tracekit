#pragma once

#include <cstdint>
#include <type_traits>

namespace tracekit::detail {

// One completed timed scope.
struct Event {
    // Not owned: must outlive the trace. Normally a string literal or __func__,
    // both of which live for the whole program.
    const char* name = nullptr;
    std::int64_t start_ns = 0;
    std::int64_t end_ns = 0;
    std::uint32_t thread_id = 1;
};

// Events are copied into buffers on every recorded scope, so they must stay
// cheap plain data: no allocation, no destructor, copyable as raw bytes.
static_assert(std::is_trivially_copyable_v<Event>);

} // namespace tracekit::detail
