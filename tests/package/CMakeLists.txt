# A stand-alone consumer project, built in CI against an installed Tracekit
# to check that find_package(tracekit) works. Not part of the main build.
cmake_minimum_required(VERSION 3.21)
project(tracekit_package_test LANGUAGES CXX)

find_package(tracekit 1.0 REQUIRED)

add_executable(tracekit_package_test main.cpp)
target_link_libraries(tracekit_package_test PRIVATE tracekit::tracekit)
