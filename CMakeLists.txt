cmake_minimum_required(VERSION 3.16)
project(ParallelKruskalMST VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDART_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

add_library(mst_core STATIC
    src/core/protocol.cpp)

target_include_directories(mst_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mst_core PUBLIC Threads::Threads)

add_executable(mst_test src/test_protocol.cpp)
target_link_libraries(mst_test PRIVATE mst_core)

