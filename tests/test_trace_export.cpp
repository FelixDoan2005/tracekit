#include <tracekit/tracekit.hpp>

#include <gtest/gtest.h>

#include <array>
#include <sstream>

using tracekit::write_chrome_trace;
using tracekit::detail::Event;

TEST(TraceExport, NoEventsGivesAnEmptyList)
{
    std::ostringstream out;
    write_chrome_trace(out, {});
    EXPECT_EQ(out.str(), R"({"traceEvents":[]})");
}

TEST(TraceExport, WritesEventsInMicrosecondsSeparatedByCommas)
{
    const std::array events{
        Event{.name = "a", .start_ns = 1'000, .end_ns = 3'500},
        Event{.name = "b", .start_ns = 12'007, .end_ns = 12'049},
    };
    std::ostringstream out;
    write_chrome_trace(out, events);
    EXPECT_EQ(out.str(), R"({"traceEvents":[)"
                         R"({"name":"a","ph":"X","ts":1.000,"dur":2.500,"pid":1,"tid":1},)"
                         R"({"name":"b","ph":"X","ts":12.007,"dur":0.042,"pid":1,"tid":1}]})");
}

TEST(TraceExport, EscapesQuotesAndBackslashesInNames)
{
    const std::array events{Event{.name = R"(say "hi" \)", .start_ns = 0, .end_ns = 0}};
    std::ostringstream out;
    write_chrome_trace(out, events);
    // Held in a variable because MSVC mishandles this raw string inside a macro argument.
    const char* expected = R"("name":"say \"hi\" \\")";
    EXPECT_NE(out.str().find(expected), std::string::npos);
}
