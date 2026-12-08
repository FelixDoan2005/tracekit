// Small wrappers, so each hot path is easy to find in the assembly.
// This file is only compiled to read its assembly, never run.
#include <tracekit/tracekit.hpp>

#include <cstdint>

// extern "C" keeps the name readable in the assembly.
extern "C" __declspec(noinline) void mca_record(tracekit::detail::EventBuffer& buffer,
                                                const tracekit::detail::Event& event)
{
    buffer.record(event);
}

extern "C" __declspec(noinline) std::int64_t mca_now_ns()
{
    return tracekit::detail::now_ns();
}

extern "C" __declspec(noinline) void mca_scope()
{
    TRACEKIT_SCOPE("work");
}
