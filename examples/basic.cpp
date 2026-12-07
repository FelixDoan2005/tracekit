// Times a few nested functions and writes trace.json. Open it at https://ui.perfetto.dev
//
// Run from the project root (Windows):
//   make build
//   .\build\examples\Debug\tracekit_example_basic.exe
#include <tracekit/tracekit.hpp>

#include <chrono>
#include <cstdio>
#include <thread>

namespace {

// Stands in for real work.
void work_for(std::chrono::milliseconds duration)
{
    std::this_thread::sleep_for(duration);
}

void update_physics()
{
    TRACEKIT_FUNCTION();
    work_for(std::chrono::milliseconds{3});
}

void render()
{
    TRACEKIT_FUNCTION();
    {
        TRACEKIT_SCOPE("shadows");
        work_for(std::chrono::milliseconds{2});
    }
    {
        TRACEKIT_SCOPE("geometry");
        work_for(std::chrono::milliseconds{4});
    }
}

int run()
{
    for (int frame = 0; frame < 3; ++frame) {
        TRACEKIT_SCOPE("frame");
        update_physics();
        render();
    }

    if (!tracekit::save_trace("trace.json")) {
        std::puts("Could not write trace.json");
        return 1;
    }
    std::puts("Wrote trace.json");
    return 0;
}

} // namespace

int main()
{
    // The first timed scope allocates the buffer, which can throw.
    try {
        return run();
    } catch (...) {
        std::puts("Tracing failed");
        return 1;
    }
}
