#include <tracekit/detail/clock.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <limits>
#include <thread>

using tracekit::detail::Clock;
using tracekit::detail::now_ns;
using tracekit::detail::now_ns_after_work;

TEST(Clock, AgreesWithSteadyClock)
{
    // The first read can pause to calibrate, so it is done before the test starts.
    static_cast<void>(now_ns());

    const auto steady_start = Clock::now();
    const auto ours_start = now_ns();
    std::this_thread::sleep_for(std::chrono::milliseconds{50});
    const auto ours_end = now_ns();
    const auto steady_end = Clock::now();

    const auto steady = static_cast<double>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(steady_end - steady_start).count());
    const auto ours = static_cast<double>(ours_end - ours_start);

    // The two clocks should differ by less than 1%.
    EXPECT_NEAR(ours, steady, steady * 0.01);
}

TEST(Clock, EndOfScopeReadNeverComesBeforeTheStart)
{
    for (int i = 0; i < 100'000; ++i) {
        const auto start = now_ns();
        const auto end = now_ns_after_work();
        ASSERT_LE(start, end);
    }
}

#ifdef TRACEKIT_X86_64
using tracekit::detail::ticks_to_ns;

TEST(Clock, ConvertsTicksExactly)
{
    // A multiplier of 2^31 means half a nanosecond per tick.
    constexpr std::uint64_t half = std::uint64_t{1} << 31;
    EXPECT_EQ(ticks_to_ns(1000, half), 500U);

    // 3/4 of 2^32 means three quarters of a nanosecond per tick.
    constexpr std::uint64_t three_quarters = 3221225472;
    EXPECT_EQ(ticks_to_ns(4, three_quarters), 3U);
    EXPECT_EQ(ticks_to_ns(std::uint64_t{1} << 40, three_quarters), 824'633'720'832U);
}

TEST(Clock, ConvertsTheLargestTickCountWithoutOverflowing)
{
    constexpr std::uint64_t half = std::uint64_t{1} << 31;
    constexpr std::uint64_t largest = std::numeric_limits<std::uint64_t>::max();
    EXPECT_EQ(ticks_to_ns(largest, half), largest / 2);
}
#endif
