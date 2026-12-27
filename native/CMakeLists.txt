# Native engine. Built two ways:
#   * by the Flutter Linux runner (linux/CMakeLists.txt adds this directory)
#   * standalone for the headless renderer and tests:
#       cmake -S native -B build/native -G Ninja && cmake --build build/native
cmake_minimum_required(VERSION 3.13)
project(carrace_engine LANGUAGES C CXX)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
find_package(Threads REQUIRED)
set(CR_CORE src/world/world.cpp src/sim/sim.cpp)
set(CR_SYNTH src/audio/synth.cpp src/audio/engine_voice.cpp src/audio/tyre_voice.cpp src/audio/ambience.cpp)
add_library(carrace_engine SHARED ${CR_CORE} ${CR_SYNTH} src/audio/device.cpp src/render/gl.cpp src/render/car_model.cpp
  src/render/vegetation.cpp src/render/streaming.cpp src/render/particles.cpp src/render/renderer.cpp src/engine.cpp)
set_target_properties(carrace_engine PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON)
# Physics and terrain synthesis are far too slow at -O0, so debug builds of the
# Flutter app still optimise the engine.
target_compile_options(carrace_engine PRIVATE -Wall -O2)
target_include_directories(carrace_engine SYSTEM PRIVATE third_party)
target_include_directories(carrace_engine PUBLIC include)
target_link_libraries(carrace_engine PRIVATE EGL GLESv2 Threads::Threads ${CMAKE_DL_LIBS} m)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  add_executable(headless tools/headless.cpp)
  target_link_libraries(headless PRIVATE carrace_engine EGL GLESv2)
  add_executable(physics_tests tests/physics_tests.cpp ${CR_CORE})
  # Drives the simulation and writes what it sounds like to a WAV file.
  add_executable(sound_render tools/sound_render.cpp ${CR_CORE} ${CR_SYNTH})
  add_executable(audio_tests tests/audio_tests.cpp ${CR_CORE} ${CR_SYNTH})
  set_target_properties(headless physics_tests sound_render audio_tests PROPERTIES CXX_STANDARD 17)
  foreach(t physics_tests sound_render audio_tests)
    target_compile_options(${t} PRIVATE -O2)
  endforeach()
  enable_testing()
  add_test(NAME audio COMMAND audio_tests)
  foreach(g RANGE 0 6)
    add_test(NAME physics_group_${g} COMMAND physics_tests ${g})
  endforeach()
endif()
