cmake_minimum_required(VERSION 3.20)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

project(image-manip LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(IMAGE_MANIP_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(IMAGE_MANIP_BUILD_BENCHMARKS "Build benchmark suite" OFF)
option(IMAGE_MANIP_BENCH_OPENCV "Enable OpenCV benchmarks if OpenCV is found" ON)
option(IMAGE_MANIP_BENCH_BOOST_GIL "Enable Boost.GIL benchmarks if Boost is found" ON)
option(IMAGE_MANIP_BENCH_CIMG "Enable CImg benchmarks if CImg.h is found" ON)
option(IMAGE_MANIP_FETCH_CIMG "Download pinned CImg.h for benchmarks if not installed" OFF)
option(IMAGE_MANIP_ENABLE_SANITIZER_ADDRESS "Enable address sanitizer" OFF)
option(IMAGE_MANIP_ENABLE_SANITIZER_LEAK "Enable leak sanitizer" OFF)
option(IMAGE_MANIP_ENABLE_SANITIZER_UNDEFINED "Enable undefined behavior sanitizer" OFF)
option(IMAGE_MANIP_ENABLE_SANITIZER_THREAD "Enable thread sanitizer" OFF)
option(IMAGE_MANIP_ENABLE_SANITIZER_MEMORY "Enable memory sanitizer" OFF)
option(IMAGE_MANIP_ENABLE_CLANG_TIDY "Enable clang-tidy static analysis" OFF)
option(IMAGE_MANIP_ENABLE_CPPCHECK "Enable cppcheck static analysis" OFF)

add_library(image_manip_warnings INTERFACE)
add_library(image-manip-warnings ALIAS image_manip_warnings)
add_library(image_manip_options INTERFACE)

include(cmake/CompilerWarnings.cmake)
image_manip_set_project_warnings(
    image_manip_warnings
    ${IMAGE_MANIP_WARNINGS_AS_ERRORS}
    ""
    ""
    ""
    ""
)

include(cmake/Sanitizers.cmake)
image_manip_enable_sanitizers(
    image_manip_options
    ${IMAGE_MANIP_ENABLE_SANITIZER_ADDRESS}
    ${IMAGE_MANIP_ENABLE_SANITIZER_LEAK}
    ${IMAGE_MANIP_ENABLE_SANITIZER_UNDEFINED}
    ${IMAGE_MANIP_ENABLE_SANITIZER_THREAD}
    ${IMAGE_MANIP_ENABLE_SANITIZER_MEMORY}
)

include(CTest)

if(BUILD_TESTING)
    # Download and configure GoogleTest before enabling global static analyzers
    # so third-party code is not linted
    include(FetchContent)

    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
    )

    FetchContent_MakeAvailable(googletest)

    include(GoogleTest)
endif()

if(IMAGE_MANIP_BUILD_BENCHMARKS)
    # Download and configure Google Benchmark before enabling global static analyzers
    # so third-party code is not linted
    include(FetchContent)

    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        googlebenchmark
        URL https://github.com/google/benchmark/archive/refs/tags/v1.9.1.zip
    )

    FetchContent_MakeAvailable(googlebenchmark)
endif()

include(cmake/StaticAnalyzers.cmake)
if(IMAGE_MANIP_ENABLE_CLANG_TIDY)
    # WarningsAsErrors is configured per-tier in .clang-tidy
    image_manip_enable_clang_tidy(image_manip_options OFF)
endif()
if(IMAGE_MANIP_ENABLE_CPPCHECK)
    image_manip_enable_cppcheck(${IMAGE_MANIP_WARNINGS_AS_ERRORS} "")
endif()

# Third-party stb implementation compiled separately so static analyzers do not lint external C code
add_library(stb_impl OBJECT src/stb_impl.cpp)
target_include_directories(stb_impl SYSTEM PRIVATE external)
target_link_libraries(stb_impl PRIVATE image_manip_options)
set_target_properties(stb_impl PROPERTIES CXX_CLANG_TIDY "" CXX_CPPCHECK "")

# Image manipulation library
add_library(image-manip
    src/io.cpp
    $<TARGET_OBJECTS:stb_impl>
)

target_include_directories(image-manip PUBLIC include)
target_include_directories(image-manip SYSTEM PRIVATE external)
target_link_libraries(image-manip PRIVATE image_manip_warnings image_manip_options)

if(BUILD_TESTING)
    # Build the tests
    add_executable(test_image
        tests/test_image.cpp
    )

    target_link_libraries(test_image
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_image)

    add_executable(test_pipeline
        tests/test_pipeline.cpp
    )

    target_link_libraries(test_pipeline
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_pipeline)

    add_executable(test_brightness
        tests/test_brightness.cpp
    )

    target_link_libraries(test_brightness
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_brightness)

    add_executable(test_numeric
        tests/test_numeric.cpp
    )

    target_link_libraries(test_numeric
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_numeric)

    add_executable(test_transform
        tests/test_transform.cpp
    )

    target_link_libraries(test_transform
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_transform)

    add_executable(test_filters
        tests/test_filters.cpp
    )

    target_link_libraries(test_filters
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_filters)

    add_executable(test_io
        tests/test_io.cpp
    )

    target_link_libraries(test_io
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_io)

    add_executable(test_view
        tests/test_view.cpp
    )

    target_link_libraries(test_view
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_view)

    add_executable(test_convolve
        tests/test_convolve.cpp
    )

    target_link_libraries(test_convolve
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_convolve)

    add_executable(test_gaussian
        tests/test_gaussian.cpp
    )

    target_link_libraries(test_gaussian
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_gaussian)

    # the neuroimaging benchmark's input and reference check (needs no OpenCV)
    add_executable(test_neuro_display
        tests/test_neuro_display.cpp
    )

    target_include_directories(test_neuro_display PRIVATE benchmarks/neuro)
    target_link_libraries(test_neuro_display
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_neuro_display)

    # memory use of the benchmark's lookup table; the comparison with OpenCV is
    # only built together with the benchmarks
    add_executable(test_neuro_memory
        tests/test_neuro_memory.cpp
    )

    target_include_directories(test_neuro_memory PRIVATE benchmarks/neuro)
    target_link_libraries(test_neuro_memory
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    if(IMAGE_MANIP_BUILD_BENCHMARKS AND IMAGE_MANIP_BENCH_OPENCV)
        find_package(OpenCV QUIET COMPONENTS core)
    endif()
    if(OpenCV_FOUND)
        target_include_directories(test_neuro_memory SYSTEM PRIVATE ${OpenCV_INCLUDE_DIRS})
        target_link_libraries(test_neuro_memory PRIVATE ${OpenCV_LIBS})
        target_compile_definitions(test_neuro_memory PRIVATE IMAGE_MANIP_HAS_OPENCV=1)
    else()
        target_compile_definitions(test_neuro_memory PRIVATE IMAGE_MANIP_HAS_OPENCV=0)
    endif()

    gtest_discover_tests(test_neuro_memory)

    # the proofs of concept in benchmarks/neuro/poc
    add_executable(test_neuro_poc
        tests/test_neuro_poc.cpp
    )

    target_include_directories(test_neuro_poc PRIVATE benchmarks/neuro benchmarks/neuro/poc)
    target_link_libraries(test_neuro_poc
        PRIVATE image-manip image_manip_warnings image_manip_options GTest::gtest_main
    )

    gtest_discover_tests(test_neuro_poc)

    find_package(ZLIB QUIET)
    if(ZLIB_FOUND)
        add_executable(test_neuro_nifti
            tests/test_neuro_nifti.cpp
        )

        target_include_directories(test_neuro_nifti PRIVATE benchmarks/neuro/poc)
        target_link_libraries(test_neuro_nifti
            PRIVATE image-manip image_manip_warnings image_manip_options ZLIB::ZLIB
                GTest::gtest_main
        )

        gtest_discover_tests(test_neuro_nifti)
    else()
        message(STATUS "zlib not found: skipping test_neuro_nifti")
    endif()

    # Build the examples and demos
    add_executable(copy_image
        examples/copy_image.cpp
    )

    target_link_libraries(copy_image
        PRIVATE image-manip image_manip_warnings image_manip_options
    )

    add_executable(demo_grayscale
        examples/demo_grayscale.cpp
    )

    target_link_libraries(demo_grayscale
        PRIVATE image-manip image_manip_warnings image_manip_options
    )

    add_executable(demo_overlay
        examples/demo_overlay.cpp
    )

    target_link_libraries(demo_overlay
        PRIVATE image-manip image_manip_warnings image_manip_options
    )

endif()

if(IMAGE_MANIP_BUILD_BENCHMARKS)
    if(IMAGE_MANIP_BENCH_OPENCV)
        find_package(OpenCV QUIET COMPONENTS core imgproc)
    endif()

    if(IMAGE_MANIP_BENCH_BOOST_GIL)
        find_package(Boost QUIET CONFIG)
    endif()

    set(IMAGE_MANIP_CIMG_DIR "")
    if(IMAGE_MANIP_BENCH_CIMG)
        find_path(IMAGE_MANIP_CIMG_INCLUDE_DIR NAMES CImg.h)
        if(IMAGE_MANIP_CIMG_INCLUDE_DIR)
            set(IMAGE_MANIP_CIMG_DIR "${IMAGE_MANIP_CIMG_INCLUDE_DIR}")
        elseif(IMAGE_MANIP_FETCH_CIMG)
            set(_cimg_fetch_dir "${CMAKE_BINARY_DIR}/_deps/cimg-src")
            set(_cimg_header "${_cimg_fetch_dir}/CImg.h")
            if(NOT EXISTS "${_cimg_header}")
                file(MAKE_DIRECTORY "${_cimg_fetch_dir}")
                message(STATUS "Downloading pinned CImg.h (v.4.1.1) for benchmarks...")
                file(DOWNLOAD
                    "https://raw.githubusercontent.com/GreycLab/CImg/v.4.1.1/CImg.h"
                    "${_cimg_header}"
                    STATUS _cimg_dl_status
                    TLS_VERIFY ON
                )
                list(GET _cimg_dl_status 0 _cimg_dl_code)
                if(NOT _cimg_dl_code EQUAL 0)
                    list(GET _cimg_dl_status 1 _cimg_dl_msg)
                    file(REMOVE "${_cimg_header}")
                    message(WARNING "Failed to download CImg.h: ${_cimg_dl_msg}. Skipping CImg benchmarks.")
                endif()
            endif()
            if(EXISTS "${_cimg_header}")
                set(IMAGE_MANIP_CIMG_DIR "${_cimg_fetch_dir}")
            endif()
        endif()
    endif()

    add_executable(bench_image
        benchmarks/bench_main.cpp
        benchmarks/bench_ops_vs_opencv.cpp
        benchmarks/bench_design.cpp
        benchmarks/bench_external.cpp
        benchmarks/virtual_baseline.cpp
    )

    target_include_directories(bench_image PRIVATE benchmarks)
    target_link_libraries(bench_image
        PRIVATE image-manip image_manip_warnings image_manip_options benchmark::benchmark
    )

    if(IMAGE_MANIP_BENCH_OPENCV AND OpenCV_FOUND)
        message(STATUS "OpenCV ${OpenCV_VERSION} found: enabling OpenCV comparison benchmarks")
        target_include_directories(bench_image SYSTEM PRIVATE ${OpenCV_INCLUDE_DIRS})
        target_link_libraries(bench_image PRIVATE ${OpenCV_LIBS})
        target_compile_definitions(bench_image PRIVATE IMAGE_MANIP_HAS_OPENCV=1)
    else()
        message(STATUS "OpenCV benchmarks disabled or OpenCV not found")
        target_compile_definitions(bench_image PRIVATE IMAGE_MANIP_HAS_OPENCV=0)
    endif()

    if(IMAGE_MANIP_BENCH_BOOST_GIL AND Boost_FOUND)
        if(TARGET Boost::headers)
            target_link_libraries(bench_image PRIVATE Boost::headers)
        else()
            target_include_directories(bench_image SYSTEM PRIVATE ${Boost_INCLUDE_DIRS})
        endif()
        message(STATUS "Boost ${Boost_VERSION} found: enabling Boost.GIL comparison benchmarks")
        target_compile_definitions(bench_image PRIVATE IMAGE_MANIP_HAS_BOOST_GIL=1)
    else()
        message(STATUS "Boost.GIL benchmarks disabled or Boost not found")
        target_compile_definitions(bench_image PRIVATE IMAGE_MANIP_HAS_BOOST_GIL=0)
    endif()

    if(IMAGE_MANIP_BENCH_CIMG AND IMAGE_MANIP_CIMG_DIR)
        message(STATUS "CImg found at ${IMAGE_MANIP_CIMG_DIR}: enabling CImg comparison benchmarks")
        target_include_directories(bench_image SYSTEM PRIVATE "${IMAGE_MANIP_CIMG_DIR}")
        target_compile_definitions(bench_image PRIVATE IMAGE_MANIP_HAS_CIMG=1 cimg_display=0 cimg_verbosity=0)
    else()
        message(STATUS "CImg benchmarks disabled or CImg.h not found (set -DIMAGE_MANIP_FETCH_CIMG=ON to fetch)")
        target_compile_definitions(bench_image PRIVATE IMAGE_MANIP_HAS_CIMG=0)
    endif()

    # Neuroimaging benchmark (#46): needs OpenCV, and has its own timing and flags
    if(IMAGE_MANIP_BENCH_OPENCV AND OpenCV_FOUND)
        add_executable(bench_neuro
            benchmarks/neuro/bench_neuro.cpp
        )

        target_include_directories(bench_neuro SYSTEM PRIVATE ${OpenCV_INCLUDE_DIRS})
        target_link_libraries(bench_neuro
            PRIVATE image-manip image_manip_warnings image_manip_options ${OpenCV_LIBS}
        )
    else()
        message(STATUS "OpenCV not found: skipping bench_neuro")
    endif()

    # Proofs of concept behind the presentation's fixes and next steps
    add_executable(poc_fixes benchmarks/neuro/poc/poc_fixes.cpp)
    target_link_libraries(poc_fixes
        PRIVATE image-manip image_manip_warnings image_manip_options
    )

    add_executable(pipeline_example benchmarks/neuro/poc/pipeline_example.cpp)
    target_link_libraries(pipeline_example
        PRIVATE image-manip image_manip_warnings image_manip_options
    )

    find_package(ZLIB QUIET)
    if(ZLIB_FOUND)
        add_executable(poc_volume benchmarks/neuro/poc/poc_volume.cpp)
        target_link_libraries(poc_volume
            PRIVATE image-manip image_manip_warnings image_manip_options ZLIB::ZLIB
        )
    else()
        message(STATUS "zlib not found: skipping poc_volume")
    endif()
endif()
