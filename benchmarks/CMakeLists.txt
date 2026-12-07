find_package(Threads REQUIRED)

add_executable(tracekit_benchmark benchmark.cpp)
target_link_libraries(tracekit_benchmark PRIVATE tracekit::tracekit Threads::Threads)
