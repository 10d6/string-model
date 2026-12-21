cmake_minimum_required(VERSION 3.22)
project(stringmodel LANGUAGES C CXX)   # C (and OBJC/OBJCXX on macOS) for the plugin build
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

# Optimised unless asked otherwise: with no build type, CMake compiles at -O0
# (synthkit only defaults to Release when it is the top-level project), so
# local renders, labs and evaluation tools ran several times slower than CI.
# -DCMAKE_BUILD_TYPE=Debug (or RelWithDebInfo) still picks another.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (default Release)" FORCE)
endif()

add_subdirectory(synthkit)
include(CTest)

synthkit_add_synth(stringmodel SOURCES src/Synth.cpp)
# Test builds only: -DSM_KEYCHECK_STRICT=ON makes any break of the key check
# (src/Synth.cpp checkKeys) stop the render, so the stress test fails on it
# (CI runs it so). Never for a build anyone plays: it aborts.
option(SM_KEYCHECK_STRICT "Abort the render when the key check trips (test builds)" OFF)
if(SM_KEYCHECK_STRICT)
  target_compile_definitions(stringmodel_synth PRIVATE SM_KEYCHECK_STRICT=1)
endif()
# A/B builds only: -DSM_NO_MERGE=ON keeps open strings on the full segmented
# path (docs/MODEL.md "Open strings").
option(SM_NO_MERGE "Never merge an open string's segments (A/B builds)" OFF)
if(SM_NO_MERGE)
  add_compile_definitions(SM_NO_MERGE=1)
endif()

# A/B builds only: -DSM_NO_SLEEP=ON keeps the instrument awake (src/Synth.cpp
# sleepCheck), to compare renders and costs with sleep.
option(SM_NO_SLEEP "Never let the instrument sleep (A/B builds)" OFF)
if(SM_NO_SLEEP)
  target_compile_definitions(stringmodel_synth PRIVATE SM_NO_SLEEP=1)
endif()
# Listening-test builds only: -DSM_FRICTION_CANDIDATE=ON is 13.2b's compromise
# friction (slip-drop floor 0.4, heat paths x2; docs/EVALUATION.md "Attacks and
# sustains by ear"). Never for a build anyone plays.
option(SM_FRICTION_CANDIDATE "The compromise friction of 13.2b (listening-test builds)" OFF)
if(SM_FRICTION_CANDIDATE)
  add_compile_definitions(SM_FRICTION_CANDIDATE=1)
endif()

# The browser build: WebAssembly SIMD (every current browser has it) lets the
# radiation's 120 modes and other plain loops run four at a time.
if(SYNTHKIT_WASM)
  target_compile_options(stringmodel_synth PRIVATE -msimd128)
endif()

# Offline model experiments (no synthkit): one string, and the whole
# instrument driven by a note list. See docs/MODEL.md.
if(NOT SYNTHKIT_WASM)
  add_executable(string_lab tools/string_lab.cpp)
  add_executable(instrument_lab tools/instrument_lab.cpp)
  add_executable(radiation_lab tools/radiation_lab.cpp)
  add_executable(bowing_lab tools/bowing_lab.cpp)
  add_executable(admittance_lab tools/admittance_lab.cpp)
  add_executable(performer_fuzz tools/performer_fuzz.cpp)
  # Every way a note starts and stops (Keys, Performer); CI runs it.
  add_executable(key_tests tests/key_tests.cpp)
  # Poly's extra players are re-set on the audio thread: no allocation (CI runs it).
  add_executable(reprepare_tests tests/reprepare_tests.cpp)
  target_compile_features(reprepare_tests PRIVATE cxx_std_20)
  target_compile_features(radiation_lab PRIVATE cxx_std_20)
  target_compile_features(string_lab PRIVATE cxx_std_20)
  target_compile_features(instrument_lab PRIVATE cxx_std_20)
  target_compile_features(bowing_lab PRIVATE cxx_std_20)
  target_compile_features(admittance_lab PRIVATE cxx_std_20)
  target_compile_features(performer_fuzz PRIVATE cxx_std_20)
  target_compile_features(key_tests PRIVATE cxx_std_20)
endif()
