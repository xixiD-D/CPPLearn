cmake_minimum_required(VERSION 3.14)
project(memory_pool LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MEMPOOL_DEBUG "Enable fixed-pool double-free detection" OFF)

add_library(memory_pool
    fixedPool/mempool.cpp
    varPool/mp_pool.cpp
)
target_include_directories(memory_pool PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/fixedPool
    ${CMAKE_CURRENT_SOURCE_DIR}/varPool
)

if(MEMPOOL_DEBUG)
    target_compile_definitions(memory_pool PUBLIC MEMPOOL_DEBUG)
endif()

if(MSVC)
    target_compile_options(memory_pool PRIVATE /W4)
else()
    target_compile_options(memory_pool PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()

add_executable(fixed_memory_pool_test fixedPool/mempool_test.cpp)
target_link_libraries(fixed_memory_pool_test PRIVATE memory_pool)
add_test(NAME fixed_memory_pool_test COMMAND fixed_memory_pool_test)

add_executable(variable_memory_pool_test varPool/mp_pool_test.cpp)
target_link_libraries(variable_memory_pool_test PRIVATE memory_pool)
add_test(NAME variable_memory_pool_test COMMAND variable_memory_pool_test)
