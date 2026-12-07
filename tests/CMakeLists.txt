include(FetchContent)

# GoogleTest is a development-only dependency, pinned to a release and verified by hash.
FetchContent_Declare(googletest
    URL      https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
    URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

set(gtest_force_shared_crt ON  CACHE BOOL "" FORCE) # MSVC: match the tests' runtime library
set(INSTALL_GTEST          OFF CACHE BOOL "" FORCE) # never install GoogleTest with Tracekit
set(BUILD_GMOCK            OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(tracekit_tests
    test_disabled.cpp
    test_event_buffer.cpp
    test_instrumentation.cpp
    test_scope_timer.cpp
    test_thread_safety.cpp
    test_trace_export.cpp
    test_version.cpp
)
target_link_libraries(tracekit_tests PRIVATE tracekit::tracekit GTest::gtest_main)

target_compile_definitions(tracekit_tests PRIVATE
    TRACEKIT_EXPECTED_VERSION_MAJOR=${tracekit_VERSION_MAJOR}
    TRACEKIT_EXPECTED_VERSION_MINOR=${tracekit_VERSION_MINOR}
    TRACEKIT_EXPECTED_VERSION_PATCH=${tracekit_VERSION_PATCH}
)

# Tracekit's headers compile inside consumers' code, so the tests hold them to strict warnings.
if(MSVC)
    target_compile_options(tracekit_tests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(tracekit_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

include(GoogleTest)
gtest_discover_tests(tracekit_tests)
