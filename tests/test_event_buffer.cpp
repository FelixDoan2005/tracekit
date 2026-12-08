#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>
#include <tracekit/detail/scope_timer.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <thread>

using tracekit::detail::Event;
using tracekit::detail::EventBuffer;
using tracekit::detail::global_buffer;
using tracekit::detail::ScopeTimer;
using tracekit::detail::this_thread_buffer;

namespace {

Event make_event(const char* name, std::int64_t start_ns, std::int64_t end_ns)
{
    return Event{.name = name, .start_ns = start_ns, .end_ns = end_ns};
}

} // namespace

TEST(EventBuffer, StartsEmpty)
{
    const EventBuffer buffer{10};

    EXPECT_EQ(buffer.capacity(), 10U);
    EXPECT_TRUE(buffer.events().empty());
    EXPECT_EQ(buffer.dropped(), 0U);
}

TEST(EventBuffer, RecordsEventsInOrder)
{
    EventBuffer buffer{10};
    buffer.record(make_event("first", 1, 2));
    buffer.record(make_event("second", 3, 4));

    const auto events = buffer.events();
    ASSERT_EQ(events.size(), 2U);
    EXPECT_STREQ(events[0].name, "first");
    EXPECT_EQ(events[0].start_ns, 1);
    EXPECT_EQ(events[0].end_ns, 2);
    EXPECT_STREQ(events[1].name, "second");
    EXPECT_EQ(events[1].start_ns, 3);
    EXPECT_EQ(events[1].end_ns, 4);
    EXPECT_EQ(buffer.dropped(), 0U);
}

TEST(EventBuffer, DropsEventsOnceFull)
{
    EventBuffer buffer{2};
    buffer.record(make_event("a", 1, 2));
    buffer.record(make_event("b", 3, 4));
    buffer.record(make_event("c", 5, 6));
    buffer.record(make_event("d", 7, 8));

    const auto events = buffer.events();
    ASSERT_EQ(events.size(), 2U);
    EXPECT_STREQ(events[0].name, "a");
    EXPECT_STREQ(events[1].name, "b");
    EXPECT_EQ(buffer.dropped(), 2U);
}

TEST(EventBuffer, ZeroCapacityDropsEverything)
{
    EventBuffer buffer{0};
    buffer.record(make_event("a", 1, 2));

    EXPECT_TRUE(buffer.events().empty());
    EXPECT_EQ(buffer.dropped(), 1U);
}

TEST(EventBuffer, ClearEmptiesButKeepsCapacity)
{
    EventBuffer buffer{2};
    buffer.record(make_event("a", 1, 2));
    buffer.record(make_event("b", 3, 4));
    buffer.record(make_event("c", 5, 6));

    buffer.clear();

    EXPECT_TRUE(buffer.events().empty());
    EXPECT_EQ(buffer.dropped(), 0U);
    EXPECT_EQ(buffer.capacity(), 2U);
}

TEST(EventBuffer, RecordsAgainAfterClear)
{
    EventBuffer buffer{1};
    buffer.record(make_event("old", 1, 2));
    buffer.clear();
    buffer.record(make_event("new", 3, 4));

    const auto events = buffer.events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_STREQ(events[0].name, "new");
    EXPECT_EQ(buffer.dropped(), 0U);
}

TEST(GlobalBuffer, ReturnsTheSameBufferEveryTime)
{
    EXPECT_EQ(&global_buffer(), &global_buffer());
}

TEST(GlobalBuffer, EachThreadHasItsOwnBuffer)
{
    const EventBuffer* mine = &this_thread_buffer();
    const EventBuffer* other = nullptr;
    std::thread thread{[&other] { other = &this_thread_buffer(); }};
    thread.join();

    EXPECT_NE(mine, other);
    EXPECT_EQ(mine, &this_thread_buffer());
}

TEST(GlobalBuffer, KeepsEventsFromThreadsThatHaveExited)
{
    global_buffer().clear();
    this_thread_buffer().record(make_event("main", 1, 2));
    std::thread thread{[] { this_thread_buffer().record(make_event("worker", 3, 4)); }};
    thread.join();

    EXPECT_EQ(global_buffer().events().size(), 2U);
}

TEST(GlobalBuffer, ShrinksABufferWhenItsThreadExits)
{
    global_buffer().clear();
    const EventBuffer* buffer = nullptr;
    std::thread thread{[&buffer] {
        for (int i = 0; i < 3; ++i) {
            this_thread_buffer().record(make_event("worker", i, i + 1));
        }
        buffer = &this_thread_buffer();
    }};
    thread.join();

    EXPECT_EQ(buffer->capacity(), 3U);
    EXPECT_EQ(global_buffer().events().size(), 3U);
}

TEST(GlobalBuffer, CountsAScopeThatEndsAfterTheThreadBufferIsGone)
{
    // Opens a scope while being destroyed.
    struct LateScope {
        // Nothing can throw here, because a late scope never creates a buffer.
        // NOLINTNEXTLINE(bugprone-exception-escape)
        ~LateScope() { const ScopeTimer timer{"late"}; }
    };

    global_buffer().clear();
    std::thread thread{[] {
        // Created before the thread's buffer, so it is destroyed after it.
        thread_local const LateScope late;
        static_cast<void>(&late);
        const ScopeTimer timer{"normal"};
    }};
    thread.join();

    EXPECT_EQ(global_buffer().events().size(), 1U);
    EXPECT_EQ(global_buffer().dropped(), 1U);
}
