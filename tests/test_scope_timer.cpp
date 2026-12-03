#include <tracekit/detail/clock.hpp>
#include <tracekit/detail/event.hpp>
#include <tracekit/detail/scope_timer.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <stdexcept>
#include <thread>
#include <type_traits>

using tracekit::detail::Event;
using tracekit::detail::now_ns;
using tracekit::detail::ScopeTimer;

// A copied or moved timer would record its scope twice, so all four are banned.
static_assert(!std::is_copy_constructible_v<ScopeTimer>);
static_assert(!std::is_copy_assignable_v<ScopeTimer>);
static_assert(!std::is_move_constructible_v<ScopeTimer>);
static_assert(!std::is_move_assignable_v<ScopeTimer>);

namespace {

int time_and_maybe_return_early(Event& event, bool leave_early)
{
    const ScopeTimer timer{"early_return", event};
    if (leave_early) {
        return 1;
    }
    return 2;
}

void time_and_throw(Event& event)
{
    const ScopeTimer timer{"throws", event};
    throw std::runtime_error{"leave the scope"};
}

} // namespace

TEST(Clock, NeverGoesBackwards)
{
    const auto first = now_ns();
    const auto second = now_ns();
    EXPECT_LE(first, second);
}

TEST(ScopeTimer, RecordsNameAndOrderedTimestamps)
{
    Event event;
    {
        const ScopeTimer timer{"scope", event};
    }
    EXPECT_STREQ(event.name, "scope");
    EXPECT_LE(event.start_ns, event.end_ns);
}

TEST(ScopeTimer, MeasuresAtLeastTheElapsedTime)
{
    using namespace std::chrono_literals;
    Event event;
    {
        const ScopeTimer timer{"sleep", event};
        std::this_thread::sleep_for(10ms);
    }
    EXPECT_GE(event.end_ns - event.start_ns, 10'000'000);
}

TEST(ScopeTimer, NestedScopeLiesWithinOuterScope)
{
    Event outer;
    Event inner;
    {
        const ScopeTimer outer_timer{"outer", outer};
        {
            const ScopeTimer inner_timer{"inner", inner};
        }
    }
    EXPECT_LE(outer.start_ns, inner.start_ns);
    EXPECT_LE(inner.end_ns, outer.end_ns);
}

TEST(ScopeTimer, RecordsOnEarlyReturn)
{
    Event event;
    EXPECT_EQ(time_and_maybe_return_early(event, true), 1);
    EXPECT_STREQ(event.name, "early_return");
    EXPECT_LE(event.start_ns, event.end_ns);
}

TEST(ScopeTimer, RecordsWhenExceptionLeavesScope)
{
    Event event;
    EXPECT_THROW(time_and_throw(event), std::runtime_error);
    EXPECT_STREQ(event.name, "throws");
    EXPECT_LE(event.start_ns, event.end_ns);
}
