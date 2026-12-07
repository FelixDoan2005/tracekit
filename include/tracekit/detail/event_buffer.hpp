#pragma once
#include <tracekit/detail/event.hpp>

#include <cstddef>
#include <memory>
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

// Room for each thread. At 32 bytes an event, this is 8 MiB per thread.
inline constexpr std::size_t default_capacity = 262'144;

// Owns one EventBuffer per thread and presents them as one.
class BufferRegistry {
  public:
    // Called once by each thread. The registry shares ownership, so a thread's
    // events are still there after it exits.
    [[nodiscard]] std::shared_ptr<EventBuffer> add()
    {
        const std::lock_guard lock{mutex_};
        buffers_.push_back(std::make_shared<EventBuffer>(default_capacity));
        return buffers_.back();
    }

    // A copy of every thread's events, one thread after another.
    [[nodiscard]] std::vector<Event> events() const
    {
        const std::lock_guard lock{mutex_};
        std::vector<Event> all;
        for (const auto& buffer : buffers_) {
            const auto recorded = buffer->events();
            all.insert(all.end(), recorded.begin(), recorded.end());
        }
        return all;
    }

    [[nodiscard]] std::size_t dropped() const
    {
        const std::lock_guard lock{mutex_};
        std::size_t total = 0;
        for (const auto& buffer : buffers_) {
            total += buffer->dropped();
        }
        return total;
    }

    // Empties every buffer, and frees those whose thread has exited.
    void clear()
    {
        const std::lock_guard lock{mutex_};
        std::erase_if(buffers_, [](const auto& buffer) { return buffer.use_count() == 1; });
        for (const auto& buffer : buffers_) {
            buffer->clear();
        }
    }

  private:
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<EventBuffer>> buffers_;
};

[[nodiscard]] inline BufferRegistry& global_buffer()
{
    static BufferRegistry registry;
    return registry;
}

// The calling thread's own buffer, created on first use. Threads never share
// one, so recording into it never has to wait for another thread.
[[nodiscard]] inline EventBuffer& this_thread_buffer()
{
    thread_local const std::shared_ptr<EventBuffer> buffer = global_buffer().add();
    return *buffer;
}

} // namespace tracekit::detail