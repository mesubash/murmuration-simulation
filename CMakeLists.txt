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

if(EMSCRIPTEN)
  add_compile_options(-msimd128 -pthread) # WebAssembly SIMD and threads (Web Workers)
endif()

# ---- Simulation core: pure C++, no rendering dependency ----
add_library(sim sim/flock.cpp sim/grid.cpp)
target_include_directories(sim PUBLIC sim)
target_compile_options(sim PRIVATE -Wall -Wextra -Wpedantic)
if(NOT EMSCRIPTEN)                                   # Emscripten threads come from -pthread
  find_package(Threads REQUIRED)                     # std::thread (needed explicitly on Linux)
  target_link_libraries(sim PUBLIC Threads::Threads)
endif()

# ---- WebAssembly module (emcmake only) ----
if(EMSCRIPTEN)
  add_executable(sim_wasm sim/api.cpp)
  target_link_libraries(sim_wasm PRIVATE sim)
  set_target_properties(sim_wasm PROPERTIES
    OUTPUT_NAME sim                                         # -> sim.js + sim.wasm
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/web/src/wasm)
  target_link_options(sim_wasm PRIVATE
    -O3
    -sMODULARIZE=1                  # export a factory function instead of a global
    -sEXPORT_ES6=1                  # as an ES module: import createSim from './sim.js'
    -sENVIRONMENT=web,worker        # each thread is a Web Worker running sim.js
    -pthread
    -sPTHREAD_POOL_SIZE=navigator.hardwareConcurrency # start workers up front: the main
                                    # thread can't wait for a new worker to boot
    -sINITIAL_MEMORY=64MB           # fixed heap: plenty for 50k birds; with threads,
                                    # growable memory slows down JS access to it
    -sEXPORTED_RUNTIME_METHODS=HEAPF32,UTF8ToString)
  return()                          # tests, bench and viewer are native-only
endif()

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

  # Offscreen renderer that writes videos through ffmpeg (for READMEs, sharing).
  add_executable(capture native/capture.cpp)
  target_link_libraries(capture PRIVATE sim raylib)
endif()