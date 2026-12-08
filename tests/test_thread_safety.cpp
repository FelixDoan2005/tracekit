#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>
#include <tracekit/detail/thread_id.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>
#include <vector>

using tracekit::detail::current_thread_id;
using tracekit::detail::default_capacity;
using tracekit::detail::Event;
using tracekit::detail::global_buffer;
using tracekit::detail::this_thread_buffer;

namespace {

constexpr std::size_t thread_count = 8;

// Several threads record at the same time, each into its own buffer.
void record_from_many_threads(std::size_t events_per_thread)
{
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for (std::size_t i = 0; i < thread_count; ++i) {
        threads.emplace_back([events_per_thread] {
            for (std::size_t j = 0; j < events_per_thread; ++j) {
                this_thread_buffer().record(Event{.name = "threaded", .start_ns = 0, .end_ns = 1});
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
    constexpr std::size_t events_per_thread = 100'000;
    global_buffer().clear();
    record_from_many_threads(events_per_thread);
    EXPECT_EQ(global_buffer().events().size(), thread_count * events_per_thread);
    EXPECT_EQ(global_buffer().dropped(), 0U);
}

TEST(ThreadSafety, EveryEventIsStoredOrCountedAsDropped)
{
    constexpr std::size_t extra = 1'000;
    global_buffer().clear();
    record_from_many_threads(default_capacity + extra);
    EXPECT_EQ(global_buffer().events().size(), thread_count * default_capacity);
    EXPECT_EQ(global_buffer().dropped(), thread_count * extra);
}

// Each writer numbers its events, so a torn, stale or missing event shows up as a bad number.
TEST(ThreadSafety, ExportAndClearWhileRecording)
{
    constexpr std::uint32_t writer_count = 3;
    constexpr int rounds = 50;

    global_buffer().clear();
    std::atomic<bool> stop{false};
    std::atomic<std::uint32_t> started{0};
    std::vector<std::thread> writers;
    writers.reserve(writer_count);
    for (std::uint32_t writer = 0; writer < writer_count; ++writer) {
        writers.emplace_back([&stop, &started, writer] {
            std::int64_t number = 0;
            this_thread_buffer().record(Event{.name = "n", .end_ns = 1, .thread_id = writer});
            ++started;
            while (!stop) {
                ++number;
                this_thread_buffer().record(Event{
                    .name = "n", .start_ns = number, .end_ns = number + 1, .thread_id = writer});
            }
        });
    }
    while (started < writer_count) {
    }

    std::size_t torn = 0;
    std::size_t out_of_order = 0;
    for (int round = 0; round < rounds; ++round) {
        const auto events = global_buffer().events();
        for (std::size_t i = 0; i < events.size(); ++i) {
            if (events[i].end_ns != events[i].start_ns + 1) {
                ++torn;
            }
            if (i > 0 && events[i].thread_id == events[i - 1].thread_id &&
                events[i].start_ns != events[i - 1].start_ns + 1) {
                ++out_of_order;
            }
        }
        static_cast<void>(global_buffer().dropped());
        global_buffer().clear();
    }

    stop = true;
    for (std::thread& writer : writers) {
        writer.join();
    }
    EXPECT_EQ(torn, 0U);
    EXPECT_EQ(out_of_order, 0U);
}
