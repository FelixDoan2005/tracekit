#pragma once

#include <tracekit/detail/event.hpp>
#include <tracekit/detail/event_buffer.hpp>

#include <cstdint>
#include <fstream>
#include <ostream>
#include <span>
#include <string_view>

namespace tracekit {
namespace detail {

// Chrome Trace times are in microseconds; the nanoseconds become three decimals.
inline void write_microseconds(std::ostream& out, std::int64_t ns)
{
    out << ns / 1000 << '.' << ns / 100 % 10 << ns / 10 % 10 << ns % 10;
}

// Puts a backslash before quotes and backslashes, so a name can't break the JSON.
inline void write_escaped(std::ostream& out, std::string_view name)
{
    for (char c : name) {
        if (c == '"' || c == '\\') {
            out << '\\';
        }
        out << c;
    }
}

// Writes one event as a JSON object.
inline void write_event(std::ostream& out, const Event& event)
{
    out << R"({"name":")";
    write_escaped(out, event.name);
    out << R"(","ph":"X","ts":)";
    write_microseconds(out, event.start_ns);
    out << R"(,"dur":)";
    write_microseconds(out, event.end_ns - event.start_ns);
    out << R"(,"pid":1,"tid":)" << event.thread_id << '}';
}

} // namespace detail

inline void write_chrome_trace(std::ostream& out, std::span<const detail::Event> events)
{
    out << R"({"traceEvents":[)";
    const char* separator = "";
    for (const detail::Event& event : events) {
        out << separator;
        detail::write_event(out, event);
        separator = ",";
    }
    out << "]}";
}

// Writes everything recorded so far to a file. Returns false if that fails.
inline bool save_trace(const char* path)
{
    std::ofstream file{path};
    write_chrome_trace(file, detail::global_buffer().events());
    file.flush();
    return file.good();
}

} // namespace tracekit
