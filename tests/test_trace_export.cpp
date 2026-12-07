#include <tracekit/tracekit.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ios>
#include <iterator>
#include <limits>
#include <locale>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <utility>

using tracekit::save_trace;
using tracekit::write_chrome_trace;
using tracekit::detail::Event;
using tracekit::detail::global_buffer;

namespace {

constexpr auto int64_min = std::numeric_limits<std::int64_t>::min();
constexpr auto int64_max = std::numeric_limits<std::int64_t>::max();

std::string export_one(const Event& event)
{
    const std::array events{event};
    std::ostringstream out;
    write_chrome_trace(out, events);
    return out.str();
}

// Parses the trace with a real JSON parser, which also rejects invalid UTF-8, and
// returns the one event's name. A parse error fails the test.
std::string parsed_name(const std::string& trace)
{
    const auto json = nlohmann::json::parse(trace);
    return json.at("traceEvents").at(0).at("name").get<std::string>();
}

// A locale that groups digits in threes, as many real locales do.
struct DigitGrouping : std::numpunct<char> {
    [[nodiscard]] char do_thousands_sep() const override { return ','; }
    [[nodiscard]] std::string do_grouping() const override { return "\3"; }
};

std::locale grouping_locale()
{
    return {std::locale::classic(), new DigitGrouping}; // NOLINT(cppcoreguidelines-owning-memory)
}

// Sets the program's global locale for one test, then puts the old one back.
class GlobalLocale {
  public:
    explicit GlobalLocale(const std::locale& locale) : previous_{std::locale::global(locale)} {}
    ~GlobalLocale() { std::locale::global(previous_); }
    GlobalLocale(const GlobalLocale&) = delete;
    GlobalLocale& operator=(const GlobalLocale&) = delete;
    GlobalLocale(GlobalLocale&&) = delete;
    GlobalLocale& operator=(GlobalLocale&&) = delete;

  private:
    std::locale previous_;
};

std::string read_file(const std::filesystem::path& path)
{
    std::ifstream in{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
}

} // namespace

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
    const auto trace = export_one(Event{.name = R"(say "hi" \)"});
    // Held in a variable because MSVC mishandles this raw string inside a macro argument.
    const char* expected = R"("name":"say \"hi\" \\")";
    EXPECT_NE(trace.find(expected), std::string::npos);
    EXPECT_EQ(parsed_name(trace), R"(say "hi" \)");
}

TEST(TraceExport, EscapesControlCharacters)
{
    const char* name = "tab\t newline\n return\r bell\x07 unit\x1f end";
    const auto trace = export_one(Event{.name = name});
    EXPECT_NE(trace.find(R"(tab\t newline\n return\r bell\u0007 unit\u001f end)"),
              std::string::npos);
    EXPECT_EQ(parsed_name(trace), name);
}

TEST(TraceExport, KeepsValidUtf8)
{
    // Two-, three- and four-byte characters: "é", "日本" and an emoji.
    const char* name = "caf\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC \xF0\x9F\x8E\xAE";
    EXPECT_EQ(parsed_name(export_one(Event{.name = name})), name);
}

TEST(TraceExport, ReplacesEachInvalidUtf8ByteWithReplacementCharacter)
{
    const std::string replacement = "\xEF\xBF\xBD"; // U+FFFD
    const std::array<std::pair<const char*, std::string>, 6> cases{{
        {"a\xFF"
         "b",
         "a" + replacement + "b"}, // never valid
        {"a\x80"
         "b",
         "a" + replacement + "b"},                                 // stray continuation
        {"a\xE2\x82", "a" + replacement + replacement},            // cut short
        {"\xC0\xAF", replacement + replacement},                   // overlong
        {"\xED\xA0\x80", replacement + replacement + replacement}, // UTF-16 surrogate
        {"\xF4\x90\x80\x80", replacement + replacement + replacement + replacement}, // too large
    }};
    for (const auto& [name, expected] : cases) {
        EXPECT_EQ(parsed_name(export_one(Event{.name = name})), expected) << name;
    }
}

TEST(TraceExport, NullNameIsWrittenAsEmpty)
{
    EXPECT_EQ(parsed_name(export_one(Event{.name = nullptr})), "");
}

TEST(TraceExport, NegativeTimestamps)
{
    const auto trace = export_one(Event{.name = "n", .start_ns = -1, .end_ns = 0});
    EXPECT_NE(trace.find(R"("ts":-0.001,"dur":0.001)"), std::string::npos) << trace;
    EXPECT_NO_THROW(static_cast<void>(nlohmann::json::parse(trace)));
}

TEST(TraceExport, TimestampsAtIntegerLimits)
{
    // The full range: the duration doesn't fit in a signed 64-bit integer.
    const auto widest = export_one(Event{.name = "w", .start_ns = int64_min, .end_ns = int64_max});
    EXPECT_NE(widest.find(R"("ts":-9223372036854775.808,"dur":18446744073709551.615)"),
              std::string::npos)
        << widest;

    const auto latest = export_one(Event{.name = "l", .start_ns = int64_max, .end_ns = int64_max});
    EXPECT_NE(latest.find(R"("ts":9223372036854775.807,"dur":0.000)"), std::string::npos) << latest;

    for (const auto& trace : {widest, latest}) {
        EXPECT_NO_THROW(static_cast<void>(nlohmann::json::parse(trace)));
    }
}

TEST(TraceExport, EventEndingBeforeItStartsHasZeroDuration)
{
    const auto trace = export_one(Event{.name = "b", .start_ns = 5'000, .end_ns = 1'000});
    EXPECT_NE(trace.find(R"("ts":5.000,"dur":0.000)"), std::string::npos) << trace;
}

TEST(TraceExport, IgnoresStreamSettingsAndLeavesThemUnchanged)
{
    const std::array events{Event{
        .name = "x", .start_ns = 1'234'567'890, .end_ns = 1'234'569'999, .thread_id = 1'000'000}};
    std::ostringstream plain;
    write_chrome_trace(plain, events);

    std::ostringstream out;
    const auto locale = grouping_locale();
    out.imbue(locale);
    out << std::hex << std::uppercase << std::showpos << std::showbase << std::setprecision(3)
        << std::setfill('*') << std::setw(40);
    const auto flags = out.flags();
    write_chrome_trace(out, events);

    EXPECT_EQ(out.str(), plain.str());
    EXPECT_EQ(out.flags(), flags);
    EXPECT_EQ(out.width(), 40);
    EXPECT_EQ(out.fill(), '*');
    EXPECT_EQ(out.precision(), 3);
    EXPECT_TRUE(out.getloc() == locale);
}

TEST(SaveTrace, WritesValidJsonEvenWithGlobalLocaleSet)
{
    global_buffer().clear();
    {
        TRACEKIT_SCOPE("scope");
    }
    const auto path = std::filesystem::temp_directory_path() / "tracekit_test_locale.json";
    {
        const GlobalLocale guard{grouping_locale()};
        ASSERT_TRUE(save_trace(path.string().c_str()));
    }
    const auto json = nlohmann::json::parse(read_file(path));
    std::filesystem::remove(path);
    ASSERT_EQ(json.at("traceEvents").size(), 1U);
    EXPECT_EQ(json.at("traceEvents").at(0).at("name"), "scope");
}

TEST(SaveTrace, NeverThrows)
{
    EXPECT_TRUE(noexcept(save_trace("")));
}

TEST(SaveTrace, ReturnsFalseWhenTheFileCannotBeOpened)
{
    const auto path = std::filesystem::temp_directory_path() / "tracekit_no_such_dir" / "t.json";
    EXPECT_FALSE(save_trace(path.string().c_str()));
    EXPECT_FALSE(save_trace(nullptr));
}

// /dev/full accepts the open but fails every write, so this checks that a failure
// while flushing or closing the file is reported.
TEST(SaveTrace, ReturnsFalseWhenWritingFails)
{
#ifdef __linux__
    global_buffer().clear();
    {
        TRACEKIT_SCOPE("scope");
    }
    EXPECT_FALSE(save_trace("/dev/full"));
#else
    GTEST_SKIP() << "needs /dev/full";
#endif
}
