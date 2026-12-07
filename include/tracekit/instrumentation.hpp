#pragma once

#include <tracekit/detail/scope_timer.hpp>

#define TRACEKIT_CONCAT_INNER(a, b) a##b
#define TRACEKIT_CONCAT(a, b) TRACEKIT_CONCAT_INNER(a, b)

#ifdef TRACEKIT_DISABLED

#define TRACEKIT_SCOPE(name)
#define TRACEKIT_FUNCTION()

#else

#define TRACEKIT_SCOPE(name)                                                                       \
    ::tracekit::detail::ScopeTimer TRACEKIT_CONCAT(tracekit_timer_, __LINE__)                      \
    {                                                                                              \
        name                                                                                       \
    }

#define TRACEKIT_FUNCTION() TRACEKIT_SCOPE(__func__)

#endif