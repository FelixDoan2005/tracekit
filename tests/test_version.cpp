#include <tracekit/tracekit.hpp>

#include <gtest/gtest.h>

// The header's version macros must match project(VERSION ...) in CMakeLists.txt,
// which CMake passes in as TRACEKIT_EXPECTED_VERSION_*.
TEST(Version, MatchesCMakeProjectVersion)
{
    EXPECT_EQ(TRACEKIT_VERSION_MAJOR, TRACEKIT_EXPECTED_VERSION_MAJOR);
    EXPECT_EQ(TRACEKIT_VERSION_MINOR, TRACEKIT_EXPECTED_VERSION_MINOR);
    EXPECT_EQ(TRACEKIT_VERSION_PATCH, TRACEKIT_EXPECTED_VERSION_PATCH);
}
