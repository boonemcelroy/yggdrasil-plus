cmake_minimum_required(VERSION 3.22)

# Link the MSVC runtime statically so the Windows plugin loads on machines
# without the Visual C++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(YggdrasilPlus VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---------------------------------------------------------------------------
# DSP core: the emulated unit, no plugin-framework dependencies.
# ---------------------------------------------------------------------------
add_library(yggdrasil_dsp STATIC src/dsp/YggdrasilDAC.cpp)
target_include_directories(yggdrasil_dsp PUBLIC src/dsp)
if(MSVC)
  target_compile_options(yggdrasil_dsp PRIVATE /O2 /fp:precise)
else()
  target_compile_options(yggdrasil_dsp PRIVATE -O3 -fno-fast-math)
endif()

# Offline renderer, used by tools/measure.py.
add_executable(yggdrasil_render tools/render.cpp)
target_link_libraries(yggdrasil_render PRIVATE yggdrasil_dsp)

# Runs audio through both models at every rate; CI runs it on every platform.
add_executable(smoke_test tools/smoke_test.cpp)
target_link_libraries(smoke_test PRIVATE yggdrasil_dsp)

# Picks the DAC8812s of the emulated LIM.
find_package(Threads REQUIRED)
add_executable(fit_lim EXCLUDE_FROM_ALL tools/fit_lim.cpp)
target_link_libraries(fit_lim PRIVATE Threads::Threads)

# ---------------------------------------------------------------------------
# Plugin (VST3 / AU / LV2 / Standalone) via JUCE. Enable with
#   -DYGGDRASIL_BUILD_PLUGIN=ON
# JUCE is fetched automatically, or point JUCE_DIR at a local checkout.
# ---------------------------------------------------------------------------
option(YGGDRASIL_BUILD_PLUGIN "Build the JUCE plugin" OFF)
if(YGGDRASIL_BUILD_PLUGIN)
  include(cmake/Plugin.cmake)
endif()
