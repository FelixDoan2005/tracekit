#pragma once
#include <tracekit/detail/event.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <new>
#include <span>
#include <vector>

namespace tracekit::detail {
// Stops the build if these atomics would hide a lock inside.
static_assert(std::atomic<std::size_t>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

// The epoch for a buffer that no registry owns. It never changes.
inline const std::atomic<std::uint64_t> unchanging_epoch{0};

// Only one thread may record into a buffer. Others may read it.
// Each buffer starts its own 64-byte cache line, so two threads never write to the same line.
class alignas(64) EventBuffer {
  public:
    explicit EventBuffer(std::size_t capacity,
                         const std::atomic<std::uint64_t>& current_epoch = unchanging_epoch)
        : events_(capacity, Event{}), current_epoch_(current_epoch)
    {
    }

    void record(const Event& event) noexcept
    {
        // A different epoch means clear was called, so this thread empties its own buffer.
        const std::uint64_t current = current_epoch_.load(std::memory_order_acquire);
        if (epoch_.load(std::memory_order_relaxed) != current) {
            clear();
            epoch_.store(current, std::memory_order_release);
        }

        // Only this thread changes the count, so reading it needs no ordering.
        const std::size_t count = recorded_.load(std::memory_order_relaxed);
        if (count < events_.size()) {
            events_[count] = event;
            // Release makes the event visible before the new count.
            recorded_.store(count + 1, std::memory_order_release);
        } else {
            dropped_.store(dropped_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        }
    }

    // Only the recording thread may call this.
    // It resets the buffer without releasing memory.
    void clear() noexcept
    {
        recorded_.store(0, std::memory_order_relaxed);
        dropped_.store(0, std::memory_order_relaxed);
    }

    // Keeps the recorded events and frees the empty space.
    // Only the recording thread may call this, with the registry locked.
    void shrink()
    {
        // Events from before a clear are not worth keeping.
        const std::size_t count = is_current() ? recorded_.load(std::memory_order_relaxed) : 0;
        const auto end = events_.begin() + static_cast<std::ptrdiff_t>(count);
        events_ = std::vector<Event>(events_.begin(), end);
        recorded_.store(count, std::memory_order_relaxed);
    }

    // False if clear was called after the last record.
    [[nodiscard]] bool is_current() const noexcept
    {
        return epoch_.load(std::memory_order_acquire) ==
               current_epoch_.load(std::memory_order_relaxed);
    }

    // Read-only access to buffer statistics (encapsulation)
    [[nodiscard]] std::size_t capacity() const noexcept { return events_.size(); }

    [[nodiscard]] std::size_t dropped() const noexcept
    {
        return dropped_.load(std::memory_order_relaxed);
    }

    // The span covers the events recorded so far.
    [[nodiscard]] std::span<const Event> events() const noexcept
    {
        return {events_.data(), recorded_.load(std::memory_order_acquire)};
    }

  private:
    std::vector<Event> events_;
    std::atomic<std::size_t> recorded_ = 0;
    std::atomic<std::size_t> dropped_ = 0;
    // The epoch these events belong to.
    std::atomic<std::uint64_t> epoch_ = 0;
    // The epoch the registry is on now.
    const std::atomic<std::uint64_t>& current_epoch_;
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
        buffers_.push_back(std::make_shared<EventBuffer>(default_capacity, epoch_));
        return buffers_.back();
    }

    // Called by a thread as it exits.
    void on_thread_exit(EventBuffer& buffer) noexcept
    {
        try {
            const std::lock_guard lock{mutex_};
            buffer.shrink();
        } catch (const std::bad_alloc&) {
            // No memory for the small copy, so the full buffer is kept.
            return;
        }
    }

    // Counts a scope that ended too late to be saved.
    void count_late() noexcept { late_dropped_.fetch_add(1, std::memory_order_relaxed); }

    // A copy of every thread's events, one thread after another.
    [[nodiscard]] std::vector<Event> events() const
    {
        // Still need this lock  clear could run while the exporter is still reading.
        // Events not read yet could then be overwritten by new ones meaning epoch 1 data is lost by
        // epoch 2 data.
        const std::lock_guard lock{mutex_};
        std::vector<Event> all;
        for (const auto& buffer : buffers_) {
            if (buffer->is_current()) {
                const auto recorded = buffer->events();
                all.insert(all.end(), recorded.begin(), recorded.end());
            }
        }
        return all;
    }

    [[nodiscard]] std::size_t dropped() const
    {
        const std::lock_guard lock{mutex_};
        std::size_t total = late_dropped_.load(std::memory_order_relaxed);
        for (const auto& buffer : buffers_) {
            if (buffer->is_current()) {
                total += buffer->dropped();
            }
        }
        return total;
    }

    // Empties every buffer, and frees those whose thread has exited.
    void clear()
    {
        const std::lock_guard lock{mutex_};
        late_dropped_.store(0, std::memory_order_relaxed);
        std::erase_if(buffers_, [](const auto& buffer) { return buffer.use_count() == 1; });
        // No buffer is touched here, so each one keeps a single writer.
        epoch_.fetch_add(1, std::memory_order_release);
    }

  private:
    mutable std::mutex mutex_;
    std::atomic<std::uint64_t> epoch_ = 0;
    std::atomic<std::size_t> late_dropped_ = 0;
    std::vector<std::shared_ptr<EventBuffer>> buffers_;
};

[[nodiscard]] inline BufferRegistry& global_buffer()
{
    // Never destroyed, because threads may still be recording as the program exits.
    static auto* const registry = new BufferRegistry;
    return *registry;
}

// True once this thread's buffer holder has been destroyed.
// A bool has no destructor, so it can still be read while the thread shuts down.
inline thread_local bool thread_finished = false;

// Shrinks the buffer when its thread exits.
struct ThreadBuffer {
    std::shared_ptr<EventBuffer> buffer = global_buffer().add();

    ThreadBuffer() = default;
    ~ThreadBuffer()
    {
        thread_finished = true;
        global_buffer().on_thread_exit(*buffer);
    }

    ThreadBuffer(const ThreadBuffer&) = delete;
    ThreadBuffer& operator=(const ThreadBuffer&) = delete;
    ThreadBuffer(ThreadBuffer&&) = delete;
    ThreadBuffer& operator=(ThreadBuffer&&) = delete;
};

// The calling thread's own buffer, created on first use. Threads never share
// one, so recording into it never has to wait for another thread.
[[nodiscard]] inline EventBuffer& this_thread_buffer()
{
    thread_local const ThreadBuffer mine;
    return *mine.buffer;
}

// Null once the thread is shutting down.
[[nodiscard]] inline EventBuffer* this_thread_buffer_if_alive()
{
    return thread_finished ? nullptr : &this_thread_buffer();
}

} // namespace tracekit::detail