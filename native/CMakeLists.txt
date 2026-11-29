cmake_minimum_required(VERSION 3.22.1)
project(unitydroid LANGUAGES CXX)

find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(unitydroid_core STATIC
  src/lifecycle.cpp
  src/gles_device.cpp
  src/overlay.cpp
  src/render_host.cpp
  src/render_loop.cpp
  src/renderer.cpp
  src/session.cpp
  src/session_registry.cpp
  src/version.cpp
)
target_include_directories(unitydroid_core PUBLIC include)
target_compile_options(unitydroid_core PRIVATE -Wall -Wextra -Wpedantic)
# The static core is linked into libunitydroid.so, which requires PIC on Android.
set_property(TARGET unitydroid_core PROPERTY POSITION_INDEPENDENT_CODE ON)

if(ANDROID)
  # libunitydroid.so is loaded by dev.unitydroid.runtime.NativeRuntime.
  add_library(unitydroid SHARED jni/unitydroid_jni.cpp)
  target_link_libraries(unitydroid PRIVATE unitydroid_core android log EGL GLESv3)
  set_target_properties(unitydroid PROPERTIES CXX_VISIBILITY_PRESET hidden)
else()
  option(UNITYDROID_BUILD_POC "Build the host proof-of-concept driver" ON)
  if(UNITYDROID_BUILD_POC)
    add_executable(unitydroid-poc poc/main.cpp)
    target_link_libraries(unitydroid-poc PRIVATE unitydroid_core)
  endif()

  enable_testing()
  add_executable(unitydroid-tests
    tests/test_lifecycle.cpp
    tests/test_main.cpp
    tests/test_overlay.cpp
    tests/test_renderer.cpp
    tests/test_session.cpp
    tests/test_registry.cpp
    tests/test_hardening.cpp
    tests/test_render_host.cpp
    tests/test_render_loop.cpp
  )
  target_link_libraries(unitydroid-tests PRIVATE unitydroid_core)
  target_link_libraries(unitydroid-tests PRIVATE Threads::Threads)
  add_test(NAME unitydroid-tests COMMAND unitydroid-tests)
endif()
