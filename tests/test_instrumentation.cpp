#include <tracekit/tracekit.hpp>

#include <gtest/gtest.h>

using tracekit::detail::global_buffer;

TEST(Instrumentation, ScopeRecordsOneEventWithLabel)
{
    global_buffer().clear();
    {
        TRACEKIT_SCOPE("scope");
    }
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_STREQ(events[0].name, "scope");
}

TEST(Instrumentation, TwoScopesInOneBlockRecordTwoEvents)
{
    global_buffer().clear();
    {
        TRACEKIT_SCOPE("scope1");
        TRACEKIT_SCOPE("scope2");
    }
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 2U);
    EXPECT_STREQ(events[0].name, "scope2");
    EXPECT_STREQ(events[1].name, "scope1");
}

namespace {

void timed_function()
{
    TRACEKIT_FUNCTION();
}

} // namespace
TEST(Instrumentation, FunctionRecordsFunctionName)
{
    global_buffer().clear();
    {
        timed_function();
    }
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 1U);
    EXPECT_STREQ(events[0].name, "timed_function");
}
