cmake_minimum_required(VERSION 3.16)
project(arbor C)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Vendored CFW dependency sources (the test framework is added only to the test target).
file(GLOB_RECURSE CFW_SRC CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/vendor/cfw/*.c")
list(FILTER CFW_SRC EXCLUDE REGEX "/vendor/cfw/test/")

# _GNU_SOURCE exposes POSIX (realpath/readlink/lstat/…) under strict C23 on glibc.
add_compile_definitions(_GNU_SOURCE ARENA_IMPLEMENTATION MEMORY_NON_DANGLING_POINTER MEMORY_NON_GARBAGE_DATA)
include_directories("${CMAKE_SOURCE_DIR}/vendor/cfw")

add_executable(arbor src/arbor.c src/main_arbor.c ${CFW_SRC})
if(NOT MSVC)
    target_link_libraries(arbor m)
endif()

enable_testing()
add_executable(arbor_test test/test_all.c src/arbor.c ${CFW_SRC} "${CMAKE_SOURCE_DIR}/vendor/cfw/test/test.c")
if(NOT MSVC)
    target_link_libraries(arbor_test m)
endif()
add_test(NAME unit COMMAND arbor_test)
