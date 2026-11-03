cmake_minimum_required(VERSION 3.16)
project(MiniSDV LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(MINISDV_TSAN "Build with ThreadSanitizer" OFF)
if(MINISDV_TSAN)
  add_compile_options(-fsanitize=thread -g -O1)
  add_link_options(-fsanitize=thread)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

find_package(Threads REQUIRED)

# Core library: everything that can be unit-tested lives here.
add_library(minisdv_core
  src/someip.cpp
  src/heartbeat.cpp
  src/imu.cpp
  src/udp.cpp
  src/timing.cpp
)
target_include_directories(minisdv_core PUBLIC include)
target_link_libraries(minisdv_core PUBLIC Threads::Threads)

# Executables
add_executable(imu_service apps/imu_service.cpp)
target_link_libraries(imu_service PRIVATE minisdv_core)

add_executable(health_manager apps/health_manager.cpp)
target_link_libraries(health_manager PRIVATE minisdv_core)

add_executable(subscriber apps/subscriber.cpp)
target_link_libraries(subscriber PRIVATE minisdv_core)

# Tests: use the system GoogleTest (e.g. apt install libgtest-dev),
# otherwise download it at configure time.
find_package(GTest QUIET)
if(NOT GTest_FOUND)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

enable_testing()
add_executable(minisdv_tests
  tests/test_ring_buffer.cpp
  tests/test_someip.cpp
  tests/test_heartbeat.cpp
  tests/test_imu.cpp
  tests/test_timing.cpp
)
target_link_libraries(minisdv_tests PRIVATE minisdv_core GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(minisdv_tests)
