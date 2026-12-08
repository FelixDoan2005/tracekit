#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>
#include <tracekit/detail/thread_id.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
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

constexpr std::uint32_t writer_count = 3;

// Records numbered events on several threads until it is destroyed.
class Writers {
  public:
    Writers()
    {
        threads_.reserve(writer_count);
        for (std::uint32_t writer = 0; writer < writer_count; ++writer) {
            threads_.emplace_back([this, writer] { write(writer); });
        }
        while (started_ < writer_count) {
            // Wait here until every writer has recorded something.
        }
    }

    ~Writers()
    {
        stop_ = true;
        for (std::thread& thread : threads_) {
            thread.join();
        }
    }

    Writers(const Writers&) = delete;
    Writers& operator=(const Writers&) = delete;
    Writers(Writers&&) = delete;
    Writers& operator=(Writers&&) = delete;

  private:
    // The end time is always the number plus 1, so a half-written event shows up.
    void write(std::uint32_t writer)
    {
        for (std::int64_t number = 0; !stop_; ++number) {
            this_thread_buffer().record(
                Event{.name = "n", .start_ns = number, .end_ns = number + 1, .thread_id = writer});
            if (number == 0) {
                ++started_;
            }
        }
    }

    std::atomic<bool> stop_{false};
    std::atomic<std::uint32_t> started_{0};
    std::vector<std::thread> threads_;
};

// What the exports contained.
struct Totals {
    std::size_t checked = 0;
    std::size_t torn = 0;
    std::size_t out_of_order = 0;
};

// Exports once and checks every event.
void check(Totals& totals)
{
    const auto events = global_buffer().events();
    totals.checked += events.size();
    for (std::size_t i = 0; i < events.size(); ++i) {
        if (events[i].end_ns != events[i].start_ns + 1) {
            ++totals.torn;
        }
        if (i > 0 && events[i].thread_id == events[i - 1].thread_id &&
            events[i].start_ns != events[i - 1].start_ns + 1) {
            ++totals.out_of_order;
        }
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

// Export and clear take turns on one thread while others record.
TEST(ThreadSafety, ExportThenClearWhileRecording)
{
    global_buffer().clear();
    Totals totals;
    {
        const Writers writers;
        for (int round = 0; round < 50; ++round) {
            check(totals);
            static_cast<void>(global_buffer().dropped());
            global_buffer().clear();
        }
    }
    EXPECT_GT(totals.checked, 0U);
    EXPECT_EQ(totals.torn, 0U);
    EXPECT_EQ(totals.out_of_order, 0U);
}

// Clear runs on its own thread, so it can arrive while an export is reading.
TEST(ThreadSafety, ConcurrentExportAndClearWhileRecording)
{
    constexpr std::size_t enough_events = 1'000'000;
    constexpr int enough_clears = 50;

    global_buffer().clear();
    Totals totals;
    {
        const Writers writers;
        std::atomic<bool> stop{false};
        std::atomic<int> clears{0};
        std::thread clearer{[&stop, &clears] {
            while (!stop) {
                // The pause lets the buffers fill, so exports have events to check.
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
                global_buffer().clear();
                ++clears;
            }
        }};
        while (totals.checked < enough_events || clears < enough_clears) {
            check(totals);
        }
        stop = true;
        clearer.join();
    }
    EXPECT_EQ(totals.torn, 0U);
    EXPECT_EQ(totals.out_of_order, 0U);
}
