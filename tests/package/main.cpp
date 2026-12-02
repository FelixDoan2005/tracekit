#include <tracekit/tracekit.hpp>

#include <cstdio>

int main()
{
    std::printf("Found Tracekit %d.%d.%d\n", TRACEKIT_VERSION_MAJOR, TRACEKIT_VERSION_MINOR,
                TRACEKIT_VERSION_PATCH);
}
