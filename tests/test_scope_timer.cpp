#include <tracekit/detail/clock.hpp>
#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>
#include <tracekit/detail/scope_timer.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <stdexcept>
#include <thread>
#include <type_traits>

using tracekit::detail::Event;
using tracekit::detail::global_buffer;
using tracekit::detail::now_ns;
using tracekit::detail::ScopeTimer;

// A copied or moved timer would record its scope twice, so all four are banned.
static_assert(!std::is_copy_constructible_v<ScopeTimer>);
static_assert(!std::is_copy_assignable_v<ScopeTimer>);
static_assert(!std::is_move_constructible_v<ScopeTimer>);
static_assert(!std::is_move_assignable_v<ScopeTimer>);

namespace {

int time_and_maybe_return_early(bool leave_early)
{
    const ScopeTimer timer{"early_return"};
    if (leave_early) {
        return 1;
    }
    return 2;
}

void time_and_throw()
{
    const ScopeTimer timer{"throws"};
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
    global_buffer().clear();
    {
        const ScopeTimer timer{"scope"};
    }
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_STREQ(events[0].name, "scope");
    EXPECT_LE(events[0].start_ns, events[0].end_ns);
}

TEST(ScopeTimer, MeasuresAtLeastTheElapsedTime)
{
    using namespace std::chrono_literals;
    global_buffer().clear();
    {
        const ScopeTimer timer{"sleep"};
        std::this_thread::sleep_for(10ms);
    }
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_GE(events[0].end_ns - events[0].start_ns, 10'000'000);
}

TEST(ScopeTimer, NestedScopeLiesWithinOuterScope)
{
    global_buffer().clear();
    {
        const ScopeTimer outer_timer{"outer"};
        {
            const ScopeTimer inner_timer{"inner"};
        }
    }
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 2U);
    EXPECT_LE(events[1].start_ns, events[0].start_ns);
    EXPECT_LE(events[0].end_ns, events[1].end_ns);
}

TEST(ScopeTimer, RecordsOnEarlyReturn)
{
    global_buffer().clear();
    EXPECT_EQ(time_and_maybe_return_early(true), 1);
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_STREQ(events[0].name, "early_return");
    EXPECT_LE(events[0].start_ns, events[0].end_ns);
}

TEST(ScopeTimer, RecordsWhenExceptionLeavesScope)
{
    global_buffer().clear();
    EXPECT_THROW(time_and_throw(), std::runtime_error);
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_STREQ(events[0].name, "throws");
    EXPECT_LE(events[0].start_ns, events[0].end_ns);
}
