cmake_minimum_required(VERSION 3.20)
project(murmuration LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)          # -std=c++20, not -std=gnu++20
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # build/compile_commands.json for clangd

# Default to an optimized build when no type is given.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- Simulation core: pure C++, no rendering dependency ----
add_library(sim sim/flock.cpp sim/grid.cpp)
target_include_directories(sim PUBLIC sim)
target_compile_options(sim PRIVATE -Wall -Wextra -Wpedantic)
find_package(Threads REQUIRED)                       # std::thread (needed explicitly on Linux)
target_link_libraries(sim PUBLIC Threads::Threads)

# ---- Tests ----
enable_testing()
add_executable(test_sim tests/test_sim.cpp)
target_link_libraries(test_sim PRIVATE sim)
add_test(NAME test_sim COMMAND test_sim)

# ---- Benchmark: ms per simulation step at fixed bird counts ----
add_executable(bench tests/bench.cpp)
target_link_libraries(bench PRIVATE sim)

# ---- Native viewer (raylib) ----
option(BUILD_VIEWER "Build the raylib viewer" ON)
if(BUILD_VIEWER)
  find_package(raylib QUIET)            # Homebrew install, if present
  if(NOT raylib_FOUND)                  # otherwise download and build it
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
      URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
    FetchContent_MakeAvailable(raylib)
  endif()
  add_executable(murmuration native/main.cpp)
  target_link_libraries(murmuration PRIVATE sim raylib)
endif()