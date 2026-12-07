#pragma once

#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <ostream>
#include <span>
#include <string_view>

// Functions are ordered roughly in the order they are called.
// Uses write() and put() so stream formatting settings do not affect the JSON output.
namespace tracekit {

// DECLARATIONS

inline bool save_trace(const char* path) noexcept;
inline void write_chrome_trace(std::ostream& out, std::span<const detail::Event> events);

namespace detail {

inline void write_event(std::ostream& out, const Event& event);

inline void write_escaped(std::ostream& out, std::string_view text);
[[nodiscard]] inline std::size_t utf8_length(std::string_view text, std::size_t i) noexcept;

inline void write_timestamp(std::ostream& out, std::int64_t ns);
[[nodiscard]] inline std::uint64_t duration_ns(const Event& event) noexcept;
inline void write_microseconds(std::ostream& out, std::uint64_t ns, bool negative = false);

inline void write_unsigned(std::ostream& out, std::uint64_t value);
inline void write_text(std::ostream& out, std::string_view text);

} // namespace detail

// PUBLIC FUNCTIONS

// Writes all recorded events to a file.
// Returns false if opening, writing, flushing or closing the file fails.
// If writing fails partway, the file may be left incomplete.
inline bool save_trace(const char* path) noexcept
{
    if (path == nullptr) {
        return false;
    }
    try {
        // Copy first, so running out of memory leaves any existing file untouched.
        const auto events = detail::global_buffer().events();
        std::ofstream file{path, std::ios::binary};
        if (!file) {
            return false;
        }
        write_chrome_trace(file, events);
        file.close(); // Sets failbit if the final flush or close fails.
        return !file.fail();
    } catch (...) {
        return false;
    }
}

// Writes the given events as Chrome Trace JSON.
// The stream's settings, such as its locale, do not affect the output and are not changed.
inline void write_chrome_trace(std::ostream& out, std::span<const detail::Event> events)
{
    detail::write_text(out, R"({"traceEvents":[)");
    const char* separator = ""; // So the first event doesn't start with a comma.
    for (const detail::Event& event : events) {
        detail::write_text(out, separator);
        detail::write_event(out, event);
        separator = ",";
    }
    detail::write_text(out, "]}");
}

namespace detail {

// ONE EVENT

// A null name is written as an empty string.
inline void write_event(std::ostream& out, const Event& event)
{
    write_text(out, R"({"name":")");
    if (event.name != nullptr) {
        write_escaped(out, event.name);
    }
    write_text(out, R"(","ph":"X","ts":)");
    write_timestamp(out, event.start_ns);
    write_text(out, R"(,"dur":)");
    write_microseconds(out, duration_ns(event));
    write_text(out, R"(,"pid":1,"tid":)");
    write_unsigned(out, event.thread_id);
    out.put('}');
}

// NAMES

// Writes a name as the inside of a JSON string.
// Runs of ordinary characters are written in one go.
// Invalid UTF-8 bytes become U+FFFD, the replacement character.
inline void write_escaped(std::ostream& out, std::string_view text)
{
    std::size_t run_start = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const auto c = static_cast<unsigned char>(text[i]);
        std::string_view replacement; // Stays empty for other control characters.

        switch (c) {
        case '"':
            replacement = R"(\")";
            break;
        case '\\':
            replacement = R"(\\)";
            break;
        case '\b':
            replacement = R"(\b)";
            break;
        case '\f':
            replacement = R"(\f)";
            break;
        case '\n':
            replacement = R"(\n)";
            break;
        case '\r':
            replacement = R"(\r)";
            break;
        case '\t':
            replacement = R"(\t)";
            break;
        default:
            if (c >= 0x20) {
                const auto length = utf8_length(text, i);
                if (length != 0) {
                    i += length; // A valid character joins the current run.
                    continue;
                }
                replacement = R"(�)";
            }
            break;
        }

        // Write the run before this byte, then its replacement.
        write_text(out, text.substr(run_start, i - run_start));
        if (replacement.empty()) {
            constexpr std::string_view hex = "0123456789abcdef";
            const std::array<char, 6> unicode{'\\', 'u', '0', '0', hex[c >> 4U], hex[c & 0xFU]};
            out.write(unicode.data(), unicode.size());
        } else {
            write_text(out, replacement);
        }
        ++i;
        run_start = i;
    }
    write_text(out, text.substr(run_start));
}

// Returns the length of the valid UTF-8 character at text[i], or 0 if it is invalid.
// Rejects overlong forms, UTF-16 surrogates and values above U+10FFFF, as JSON requires.
[[nodiscard]] inline std::size_t utf8_length(std::string_view text, std::size_t i) noexcept
{
    const auto byte = [&text](std::size_t k) { return static_cast<unsigned char>(text[k]); };
    const unsigned char lead = byte(i);
    unsigned char low = 0x80; // The allowed range of the second byte.
    unsigned char high = 0xBF;
    std::size_t length = 0;

    if (lead < 0x80) {
        return 1;
    }
    if (lead >= 0xC2 && lead <= 0xDF) {
        length = 2;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        length = 3;
        if (lead == 0xE0) {
            low = 0xA0; // Lower would be overlong.
        } else if (lead == 0xED) {
            high = 0x9F; // Higher would be a UTF-16 surrogate.
        }
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        length = 4;
        if (lead == 0xF0) {
            low = 0x90; // Lower would be overlong.
        } else if (lead == 0xF4) {
            high = 0x8F; // Higher would be above U+10FFFF.
        }
    } else {
        return 0;
    }

    if (text.size() - i < length || byte(i + 1) < low || byte(i + 1) > high) {
        return 0;
    }
    for (std::size_t k = 2; k < length; ++k) {
        if (byte(i + k) < 0x80 || byte(i + k) > 0xBF) {
            return 0;
        }
    }
    return length;
}

// TIMES

// Uses unsigned maths so even the most negative value doesn't overflow.
inline void write_timestamp(std::ostream& out, std::int64_t ns)
{
    if (ns < 0) {
        write_microseconds(out, 0 - static_cast<std::uint64_t>(ns), true);
    } else {
        write_microseconds(out, static_cast<std::uint64_t>(ns), false);
    }
}

// Uses unsigned maths because the duration can be too large for a signed 64-bit integer.
// An event that ends before it starts gets a duration of 0.
[[nodiscard]] inline std::uint64_t duration_ns(const Event& event) noexcept
{
    if (event.end_ns <= event.start_ns) {
        return 0;
    }
    return static_cast<std::uint64_t>(event.end_ns) - static_cast<std::uint64_t>(event.start_ns);
}

// Writes nanoseconds as microseconds with three decimals.
// The default for negative is in the declaration at the top.
inline void write_microseconds(std::ostream& out, std::uint64_t ns, bool negative)
{
    if (negative) {
        out.put('-');
    }

    const auto whole = ns / 1000;
    const auto fraction = ns % 1000;

    write_unsigned(out, whole);

    const char hundreds = static_cast<char>('0' + (fraction / 100));
    const char tens = static_cast<char>('0' + ((fraction / 10) % 10));
    const char ones = static_cast<char>('0' + (fraction % 10));

    const std::array<char, 4> decimals{'.', hundreds, tens, ones};
    out.write(decimals.data(), decimals.size());
}

// BASIC OUTPUT

// std::to_chars ignores the locale, unlike operator<<.
inline void write_unsigned(std::ostream& out, std::uint64_t value)
{
    std::array<char, 20> digits{}; // The largest 64-bit value has 20 digits.
    const auto result = std::to_chars(digits.data(), digits.data() + digits.size(), value);
    out.write(digits.data(), result.ptr - digits.data());
}

inline void write_text(std::ostream& out, std::string_view text)
{
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

} // namespace detail

} // namespace tracekit
