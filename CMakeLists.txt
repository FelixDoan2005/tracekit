cmake_minimum_required(VERSION 3.21)

project(tracekit
    VERSION 0.1.0
    DESCRIPTION "Lightweight header-only C++20 instrumentation profiler"
    LANGUAGES CXX
)

include(GNUInstallDirs)

# ---------------------------------------------------------------------------
# Library target
# ---------------------------------------------------------------------------
add_library(tracekit INTERFACE)
add_library(tracekit::tracekit ALIAS tracekit)

target_include_directories(tracekit INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_features(tracekit INTERFACE cxx_std_20)

# ---------------------------------------------------------------------------
# Options (on by default only when Tracekit is the top-level project)
# ---------------------------------------------------------------------------
option(TRACEKIT_BUILD_TESTS      "Build Tracekit tests"      ${PROJECT_IS_TOP_LEVEL})
option(TRACEKIT_BUILD_BENCHMARKS "Build Tracekit benchmarks" ${PROJECT_IS_TOP_LEVEL})
option(TRACEKIT_BUILD_EXAMPLES   "Build Tracekit examples"   ${PROJECT_IS_TOP_LEVEL})
option(TRACEKIT_INSTALL          "Generate Tracekit install rules" ${PROJECT_IS_TOP_LEVEL})

if(TRACEKIT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(TRACEKIT_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

if(TRACEKIT_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# ---------------------------------------------------------------------------
# Install and package export (enables find_package(tracekit))
# ---------------------------------------------------------------------------
if(TRACEKIT_INSTALL)
    include(CMakePackageConfigHelpers)

    set(TRACEKIT_CMAKE_DIR ${CMAKE_INSTALL_DATADIR}/cmake/tracekit)

    install(TARGETS tracekit EXPORT tracekitTargets)
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

    install(EXPORT tracekitTargets
        FILE tracekitTargets.cmake
        NAMESPACE tracekit::
        DESTINATION ${TRACEKIT_CMAKE_DIR}
    )

    configure_package_config_file(
        cmake/tracekitConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/tracekitConfig.cmake
        INSTALL_DESTINATION ${TRACEKIT_CMAKE_DIR}
    )
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/tracekitConfigVersion.cmake
        COMPATIBILITY SameMajorVersion
        ARCH_INDEPENDENT
    )

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/tracekitConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/tracekitConfigVersion.cmake
        DESTINATION ${TRACEKIT_CMAKE_DIR}
    )
endif()
