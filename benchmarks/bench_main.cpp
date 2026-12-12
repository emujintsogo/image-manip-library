#include "bench_common.h"

#include <benchmark/benchmark.h>

#include <cstddef>
#include <cstring>
#include <exception>
#include <iostream>
#include <span>
#include <string>
#include <vector>

#if IMAGE_MANIP_HAS_OPENCV
#include <opencv2/core/version.hpp>
#endif

int main(int argc, char** argv) {
    try {
        bool allow_debug = false;
        bool skip_verify = false;
        std::vector<char*> forwarded;
        forwarded.reserve(static_cast<std::size_t>(argc));

        const std::span<char*> raw_args(argv, static_cast<std::size_t>(argc));
        for (char* arg : raw_args) {
            if (std::strcmp(arg, "--allow-debug") == 0) {
                allow_debug = true;
            } else if (std::strcmp(arg, "--skip-verify") == 0) {
                skip_verify = true;
            } else {
                forwarded.push_back(arg);
            }
        }

#ifndef NDEBUG
        std::cerr << "====================================================================\n"
                  << "WARNING: bench_image was built WITHOUT NDEBUG (Debug / unoptimized).\n"
                  << "         Benchmark timings are invalid unless built with:\n"
                  << "         cmake -DCMAKE_BUILD_TYPE=Release -DIMAGE_MANIP_BUILD_BENCHMARKS=ON\n"
                  << "====================================================================\n";
        if (!allow_debug) {
            std::cerr << "Refusing to run in Debug mode. Pass --allow-debug to override.\n";
            return 1;
        }
#else
        static_cast<void>(allow_debug);
#endif

        img_bench::register_ops_vs_opencv_benchmarks();
        img_bench::register_design_benchmarks();

        int gb_argc = static_cast<int>(forwarded.size());
        benchmark::Initialize(&gb_argc, forwarded.data());
        if (benchmark::ReportUnrecognizedArguments(gb_argc, forwarded.data())) {
            return 1;
        }

#ifdef NDEBUG
        benchmark::AddCustomContext("build_mode", "Release (NDEBUG)");
#else
        benchmark::AddCustomContext("build_mode", "Debug (NO NDEBUG)");
#endif

#if IMAGE_MANIP_HAS_OPENCV
        benchmark::AddCustomContext("opencv", CV_VERSION);
        benchmark::AddCustomContext("opencv_default_threads",
                                    std::to_string(img_bench::default_opencv_threads()));
#else
        benchmark::AddCustomContext("opencv", "disabled");
#endif

        if (!skip_verify &&
            (!img_bench::verify_ops_vs_opencv() || !img_bench::verify_design_benchmarks())) {
            std::cerr << "Pre-benchmark correctness verification FAILED.\n";
            return 1;
        }

        benchmark::RunSpecifiedBenchmarks();
        benchmark::Shutdown();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Benchmark error: " << e.what() << '\n';
        return 1;
    }
}
