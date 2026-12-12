#include "bench_common.h"

#include <benchmark/benchmark.h>

#include <cstddef>
#include <cstring>
#include <exception>
#include <iostream>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if IMAGE_MANIP_HAS_OPENCV
#include <opencv2/core/utility.hpp>
#include <opencv2/core/version.hpp>
#endif

#if IMAGE_MANIP_HAS_BOOST_GIL
#include <boost/version.hpp>
#endif

#if IMAGE_MANIP_HAS_CIMG
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
#include "CImg.h"
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
#endif

namespace {

#if IMAGE_MANIP_HAS_OPENCV
[[nodiscard]] std::string extract_build_info_field(const std::string& info, std::string_view key) {
    std::istringstream stream(info);
    std::string line;
    while (std::getline(stream, line)) {
        const std::size_t pos = line.find(key);
        if (pos == std::string::npos) {
            continue;
        }
        std::size_t start = pos + key.size();
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) {
            ++start;
        }
        std::size_t end = line.size();
        while (end > start &&
               (line[end - 1U] == '\r' || line[end - 1U] == ' ' || line[end - 1U] == '\t')) {
            --end;
        }
        if (end > start) {
            return line.substr(start, end - start);
        }
    }
    return "unknown";
}
#endif

} // namespace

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
        img_bench::register_external_benchmarks();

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
        const std::string& cv_info = cv::getBuildInformation();
        benchmark::AddCustomContext("opencv", CV_VERSION);
        benchmark::AddCustomContext("opencv_default_threads",
                                    std::to_string(img_bench::default_opencv_threads()));
        benchmark::AddCustomContext("opencv_parallel",
                                    extract_build_info_field(cv_info, "Parallel framework:"));
        benchmark::AddCustomContext("opencv_hal", extract_build_info_field(cv_info, "Custom HAL:"));
        benchmark::AddCustomContext("opencv_cpu_baseline",
                                    extract_build_info_field(cv_info, "Baseline:"));
#else
        benchmark::AddCustomContext("opencv", "disabled");
#endif

#if IMAGE_MANIP_HAS_BOOST_GIL
        benchmark::AddCustomContext("boost_gil", BOOST_LIB_VERSION);
#else
        benchmark::AddCustomContext("boost_gil", "disabled");
#endif

#if IMAGE_MANIP_HAS_CIMG
        benchmark::AddCustomContext("cimg", std::to_string(cimg_version));
#else
        benchmark::AddCustomContext("cimg", "disabled");
#endif

        if (!skip_verify &&
            (!img_bench::verify_ops_vs_opencv() || !img_bench::verify_design_benchmarks() ||
             !img_bench::verify_external_benchmarks())) {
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
