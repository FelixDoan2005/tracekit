#pragma once

#include <tracekit/detail/clock.hpp>
#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>
#include <tracekit/detail/thread_id.hpp>

namespace tracekit::detail {

// Times the enclosing scope. The clock is read on construction and again on
// destruction, so the event is completed however the scope is left: normal
// exit, return, break or exception.
class ScopeTimer {
  public:
    // The completed event is recorded into this thread's buffer on destruction.
    // The buffer is fetched here, not in the destructor: its first use allocates
    // and may throw, which a destructor must not do.
    // [[nodiscard]] warns on `ScopeTimer{"x"};`, an unnamed temporary that
    // would be destroyed immediately and time nothing.
    // end_ns stays 0 until the destructor fills it in.
    [[nodiscard]] ScopeTimer(const char* name)
        : event_{.name = name, .start_ns = now_ns(), .end_ns = 0, .thread_id = current_thread_id()}
    {
    }

    ~ScopeTimer()
    {
        event_.end_ns = now_ns_after_work();
        if (buffer_ != nullptr) {
            buffer_->record(event_);
        } else {
            global_buffer().count_late();
        }
    }

    // A copy or move would leave two objects timing one scope and record it twice.
    ScopeTimer(const ScopeTimer&) = delete;
    ScopeTimer& operator=(const ScopeTimer&) = delete;
    ScopeTimer(ScopeTimer&&) = delete;
    ScopeTimer& operator=(ScopeTimer&&) = delete;

  private:
    EventBuffer* const buffer_ = this_thread_buffer_if_alive();
    Event event_;
};

} // namespace tracekit::detail
