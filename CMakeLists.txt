cmake_minimum_required(VERSION 3.16)
project(ParallelKruskalMST VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(cmake_export_compile_commands ON)

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Threads REQUIRED)

add_library(mst_core STATIC
    src/core/protocol.cpp
    src/core/thread_pool.cpp
    src/core/kruskal.cpp)

target_include_directories(mst_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(mst_core PUBLIC Threads::Threads)

#мрежовият слой и проверки за mac/windows
#|
#|
#|
#v

set(REACTOR_SRC src/net/reactor_mac.cpp)
set(PLATFORM_NET_LIBS "")

add_executable(mst_server src/server_main.cpp ${REACTOR_SRC})
target_link_libraries(mst_server PRIVATE mst_core ${PLATFORM_NET_LIBS})

add_executable(mst_client src/client_main.cpp)
target_link_libraries(mst_client PRIVATE mst_core ${PLATFORM_NET_LIBS})

add_executable(mst_test src/test_protocol.cpp)
target_link_libraries(mst_test PRIVATE mst_core)

add_executable(mst_alg_test src/core/test_kruskal.cpp)
target_link_libraries(mst_alg_test PRIVATE mst_core)