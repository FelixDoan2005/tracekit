#pragma once
#include <tracekit/detail/event.hpp>

#include <cstddef>
#include <mutex>
#include <span>
#include <vector>

namespace tracekit::detail {
class EventBuffer {
  public:
    explicit EventBuffer(std::size_t capacity) : events_(capacity, Event{}) {}

    void record(const Event& event) noexcept
    {
        // prevents race condition - two threads writing to the same slot.
        const std::lock_guard lock{mutex_};
        if (recorded_ < events_.size()) {
            events_[recorded_] = event;
            ++recorded_;
        } else {
            ++dropped_;
        }
    }

    // Resets the buffer without releasing allocated memory.
    // Overwrites from index 0
    void clear() noexcept
    {
        const std::lock_guard lock{mutex_};
        recorded_ = 0;
        dropped_ = 0;
    }

    // Read-only access to buffer statistics (encapsulation)
    [[nodiscard]] std::size_t capacity() const noexcept { return events_.size(); }

    [[nodiscard]] std::size_t dropped() const noexcept
    {
        const std::lock_guard lock{mutex_};
        return dropped_;
    }

    // The span covers the events recorded so far. Don't call clear() while using it.
    [[nodiscard]] std::span<const Event> events() const noexcept
    {
        const std::lock_guard lock{mutex_};
        return {events_.data(), recorded_};
    }

  private:
    mutable std::mutex mutex_;
    std::vector<Event> events_;
    std::size_t recorded_ = 0;
    std::size_t dropped_ = 0;
};

inline constexpr std::size_t default_capacity = 1'048'576;
[[nodiscard]] inline EventBuffer& global_buffer()
{
    static EventBuffer buffer(default_capacity);
    return buffer;
}

} // namespace tracekit::detail