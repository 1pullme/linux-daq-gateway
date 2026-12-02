cmake_minimum_required(VERSION 3.16)
project(daq_gateway CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(daq_core
  src/logger.cpp
  src/tcp_client.cpp
)
target_include_directories(daq_core PUBLIC include)

if(WIN32)
  target_link_libraries(daq_core PUBLIC ws2_32)
  target_compile_definitions(daq_core PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

find_package(Threads REQUIRED)
target_link_libraries(daq_core PUBLIC Threads::Threads)

add_executable(daq_gateway src/main.cpp)
target_link_libraries(daq_gateway PRIVATE daq_core)

enable_testing()
add_executable(test_ring_buffer tests/test_ring_buffer.cpp)
target_link_libraries(test_ring_buffer PRIVATE daq_core)
add_test(NAME ring_buffer COMMAND test_ring_buffer)
