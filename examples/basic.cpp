// Times a pretend game running on 8 threads and writes trace.json.
// Open it at https://ui.perfetto.dev
//
// Run from the project root (Windows):
//   make build
//   .\build\examples\Debug\tracekit_example_basic.exe
#include <tracekit/tracekit.hpp>

#include <chrono>
#include <cstdio>
#include <thread>

namespace {

using std::chrono::milliseconds;

// Stands in for real work. It stays busy rather than sleeping, because short
// sleeps can overshoot by many milliseconds.
void work_for(milliseconds duration)
{
    const auto end = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < end) {
    }
}

void update_physics()
{
    TRACEKIT_FUNCTION();
    work_for(milliseconds{8});
}

void render()
{
    TRACEKIT_FUNCTION();
    {
        TRACEKIT_SCOPE("shadows");
        work_for(milliseconds{6});
    }
    {
        TRACEKIT_SCOPE("geometry");
        work_for(milliseconds{10});
    }
}

void mix_audio()
{
    for (int chunk = 0; chunk < 6; ++chunk) {
        TRACEKIT_FUNCTION();
        work_for(milliseconds{20});
    }
}

void load_assets()
{
    TRACEKIT_FUNCTION();
    {
        TRACEKIT_SCOPE("textures");
        work_for(milliseconds{50});
    }
    {
        TRACEKIT_SCOPE("models");
        work_for(milliseconds{35});
    }
}

// A job that repeats, with a pause between runs.
void repeat_job(const char* name, int times, milliseconds busy, milliseconds pause)
{
    for (int i = 0; i < times; ++i) {
        {
            TRACEKIT_SCOPE(name);
            work_for(busy);
        }
        work_for(pause);
    }
}

int run()
{
    {
        // Timed first, so that this thread is thread 1 in the trace.
        TRACEKIT_SCOPE("main_loop");

        // Seven more threads, each of which gets its own row in the trace.
        std::thread audio{mix_audio};
        std::thread loader{load_assets};
        std::thread ai{repeat_job, "ai", 5, milliseconds{18}, milliseconds{6}};
        std::thread particles{repeat_job, "particles", 8, milliseconds{9}, milliseconds{6}};
        std::thread animation{repeat_job, "animation", 6, milliseconds{12}, milliseconds{8}};
        std::thread pathfinding{repeat_job, "pathfinding", 3, milliseconds{30}, milliseconds{10}};
        std::thread network{repeat_job, "network", 10, milliseconds{4}, milliseconds{8}};

        for (int frame = 0; frame < 5; ++frame) {
            TRACEKIT_SCOPE("frame");
            update_physics();
            render();
        }

        for (std::thread* thread :
             {&audio, &loader, &ai, &particles, &animation, &pathfinding, &network}) {
            thread->join();
        }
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
