// Must come before the include: the header checks it when it is processed.
#define TRACEKIT_DISABLED

#include <tracekit/tracekit.hpp>

#include <gtest/gtest.h>

using tracekit::detail::global_buffer;

namespace {

void timed_function()
{
    TRACEKIT_FUNCTION();
}

} // namespace
TEST(Disabled, MacrosRecordNothing)
{
    global_buffer().clear();
    {
        TRACEKIT_SCOPE("TEST");
        timed_function();
    }
    const auto events = global_buffer().events();
    ASSERT_EQ(events.size(), 0U);
}
