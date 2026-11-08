cmake_minimum_required(VERSION 3.15)
project(highs_spike LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-include cstdint)

include(FetchContent)

# Pin HiGHS to release tag v1.8.0
# Reason: v1.8.0 is the latest stable release (October 2024) with full C++17 support,
# modern CMake target export (highs::highs), and official FetchContent support.
FetchContent_Declare(
    highs
    GIT_REPOSITORY https://github.com/ERGO-Code/HiGHS.git
    GIT_TAG        v1.8.0
    GIT_SHALLOW    TRUE
)

# Disable HiGHS internal testing, standalone apps, and zlib to accelerate build time
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(FAST_BUILD ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ZLIB OFF CACHE BOOL "" FORCE)

FetchContent_GetProperties(highs)
if(NOT highs_POPULATED)
    FetchContent_Populate(highs)
    # Patch all zstr.hpp headers in HiGHS to include <cstdint> for modern GCC/Clang
    file(GLOB_RECURSE ZSTR_FILES "${highs_SOURCE_DIR}/*zstr.hpp")
    foreach(zf ${ZSTR_FILES})
        file(READ "${zf}" zf_content)
        if(NOT zf_content MATCHES "#include <cstdint>")
            file(WRITE "${zf}" "#include <cstdint>\n${zf_content}")
        endif()
    endforeach()
    add_subdirectory(${highs_SOURCE_DIR} ${highs_BINARY_DIR})
endif()

add_executable(highs_spike main.cpp)

target_include_directories(highs_spike PRIVATE 
    ${highs_SOURCE_DIR}/src
    ${highs_BINARY_DIR}
)

if (TARGET highs::highs)
    target_link_libraries(highs_spike PRIVATE highs::highs)
else()
    target_link_libraries(highs_spike PRIVATE highs)
endif()
