#pragma once

#include <tracekit/detail/clock.hpp>
#include <tracekit/detail/event.hpp>

namespace tracekit::detail {

// Times the enclosing scope. The clock is read on construction and again on
// destruction, so the event is completed however the scope is left: normal
// exit, return, break or exception.
class ScopeTimer {
  public:
    // Until event storage exists, the completed event is written to `out`.
    // [[nodiscard]] warns on `ScopeTimer{"x", e};`, an unnamed temporary that
    // would be destroyed immediately and time nothing.
    // end_ns stays 0 until the destructor fills it in.
    [[nodiscard]] ScopeTimer(const char* name, Event& out) noexcept
        : out_{out}, event_{.name = name, .start_ns = now_ns(), .end_ns = 0}
    {
    }

    ~ScopeTimer()
    {
        event_.end_ns = now_ns();
        out_ = event_;
    }

    // A copy or move would leave two objects timing one scope and record it twice.
    ScopeTimer(const ScopeTimer&) = delete;
    ScopeTimer& operator=(const ScopeTimer&) = delete;
    ScopeTimer(ScopeTimer&&) = delete;
    ScopeTimer& operator=(ScopeTimer&&) = delete;

  private:
    Event& out_;
    Event event_;
};

} // namespace tracekit::detail
