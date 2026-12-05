cmake_minimum_required(VERSION 3.20)

project(image-manip LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(IMAGE_MANIP_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(IMAGE_MANIP_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

add_library(image-manip-warnings INTERFACE)
target_compile_options(image-manip-warnings INTERFACE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion>
)
if(IMAGE_MANIP_WARNINGS_AS_ERRORS)
    target_compile_options(image-manip-warnings INTERFACE
        $<$<CXX_COMPILER_ID:MSVC>:/WX>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Werror>
    )
endif()

add_library(image-manip-sanitizers INTERFACE)
if(IMAGE_MANIP_ENABLE_SANITIZERS)
    if(MSVC)
        message(FATAL_ERROR "IMAGE_MANIP_ENABLE_SANITIZERS is supported on GCC and Clang")
    endif()
    target_compile_options(image-manip-sanitizers INTERFACE
        -fsanitize=address,undefined
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all
        -g
    )
    target_link_options(image-manip-sanitizers INTERFACE
        -fsanitize=address,undefined
    )
endif()

# Image manipulation library
add_library(image-manip
    src/image.cpp
    src/io.cpp
    src/filters/grayscale.cpp
)

target_include_directories(image-manip PUBLIC include)
target_include_directories(image-manip SYSTEM PRIVATE external)
target_link_libraries(image-manip PRIVATE image-manip-warnings image-manip-sanitizers)

# GoogleTest
include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
)

FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

add_executable(test_image
    tests/test_image.cpp
)

target_link_libraries(test_image
    PRIVATE image-manip image-manip-warnings image-manip-sanitizers GTest::gtest_main
)

gtest_discover_tests(test_image)

add_executable(test_filters
    tests/test_filters.cpp
)

target_link_libraries(test_filters
    PRIVATE image-manip image-manip-warnings image-manip-sanitizers GTest::gtest_main
)

gtest_discover_tests(test_filters)

add_executable(demo_io
    tests/demo_io.cpp
)

target_link_libraries(demo_io
    PRIVATE image-manip image-manip-warnings image-manip-sanitizers
)

add_executable(demo_grayscale
    tests/demo_grayscale.cpp
)

target_link_libraries(demo_grayscale
    PRIVATE image-manip image-manip-warnings image-manip-sanitizers
)