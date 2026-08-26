cmake_minimum_required(VERSION 3.16)
project(arbor VERSION 1.1.1 LANGUAGES C)

# MSVC has no C23 support (nullptr, etc.); fail with one clear message instead of a wall of
# compile errors. Build with MinGW (gcc) or clang.
if(MSVC)
    message(FATAL_ERROR "MSVC is not supported (no C23). Use MinGW (gcc) or clang.")
endif()

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Bundled CFW dependency sources (the test framework is added only to the test target).
file(GLOB_RECURSE CFW_SRC CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/include/*.c")
list(FILTER CFW_SRC EXCLUDE REGEX "/include/test/")

# _GNU_SOURCE exposes POSIX (realpath/readlink/lstat/…) under strict C23 on glibc.
add_compile_definitions(_GNU_SOURCE ARENA_IMPLEMENTATION MEMORY_NON_DANGLING_POINTER MEMORY_NON_GARBAGE_DATA)
include_directories("${CMAKE_SOURCE_DIR}/include")

add_executable(arbor src/arbor.c src/main_arbor.c ${CFW_SRC})
target_link_libraries(arbor m)

enable_testing()
add_executable(arbor_test test/test_all.c src/arbor.c ${CFW_SRC} "${CMAKE_SOURCE_DIR}/include/test/test.c")
target_link_libraries(arbor_test m)
add_test(NAME unit COMMAND arbor_test)
