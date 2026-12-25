# C0PYC4T's core tests, without JUCE:  cmake -S tests -B build-tests && cmake --build build-tests && build-tests/core_tests
cmake_minimum_required(VERSION 3.22)
project(C0PYC4TTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(core_tests CoreTests.cpp ../core/Copycat.cpp ../core/Panels.cpp ../core/Twin.cpp)
if(NOT MSVC)
    target_compile_options(core_tests PRIVATE -Wall -Wextra -O2)
endif()
