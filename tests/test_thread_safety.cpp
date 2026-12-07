#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>
#include <tracekit/detail/thread_id.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

using tracekit::detail::current_thread_id;
using tracekit::detail::Event;
using tracekit::detail::EventBuffer;

namespace {

constexpr std::size_t thread_count = 8;
constexpr std::size_t events_per_thread = 100'000;
constexpr std::size_t total_events = thread_count * events_per_thread;

// Several threads record into the same buffer at the same time.
void record_from_many_threads(EventBuffer& buffer)
{
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for (std::size_t i = 0; i < thread_count; ++i) {
        threads.emplace_back([&buffer] {
            for (std::size_t j = 0; j < events_per_thread; ++j) {
                buffer.record(Event{.name = "threaded", .start_ns = 0, .end_ns = 1});
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
}

} // namespace

TEST(ThreadSafety, EachThreadGetsItsOwnId)
{
    const auto mine = current_thread_id();
    std::uint32_t other = 0;
    std::thread thread{[&other] { other = current_thread_id(); }};
    thread.join();
    EXPECT_NE(mine, other);
    EXPECT_EQ(mine, current_thread_id());
}

TEST(ThreadSafety, NoEventsAreLost)
{
    EventBuffer buffer{total_events};
    record_from_many_threads(buffer);
    EXPECT_EQ(buffer.events().size(), total_events);
    EXPECT_EQ(buffer.dropped(), 0U);
}

TEST(ThreadSafety, EveryEventIsStoredOrCountedAsDropped)
{
    EventBuffer buffer{total_events / 2};
    record_from_many_threads(buffer);
    EXPECT_EQ(buffer.events().size(), total_events / 2);
    EXPECT_EQ(buffer.dropped(), total_events / 2);
}
