// run_main.cpp - Headless ISP pipeline runner.
//
// Loads a raw image + TOML calibration config, runs the full pipeline and
// saves the final 8-bit sRGB image. Useful for batch processing, CI golden
// image generation and debugging without the GUI.
//
// Usage:
//   isp_run --input <raw.png> [--config <session.toml>]
//           [--output <out.png>] [--bits 12] [--debug <dir>] [--exposure 1000]
#include "core/pipeline.h"
#include "config/session_config.h"
#include "config/toml_io.h"
#include "utils/image_io.h"
#include "utils/logger.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

using namespace isp;

static void print_usage(const char* exe) {
    std::cerr << "Usage: " << exe << " --input <raw.png> [options]\n"
              << "Options:\n"
              << "  --input <path>     Input raw image (16-bit Bayer or 8-bit)\n"
              << "  --config <path>    TOML calibration config (optional)\n"
              << "  --output <path>    Output sRGB image (default: out.png)\n"
              << "  --bits <N>         Effective bit depth (default: auto/inferred)\n"
              << "  --exposure <us>    Exposure in microseconds (default: 1000)\n"
              << "  --debug <dir>      Dump intermediate images to this dir\n"
              << "  --log <path>       Write log to file (default: stderr)\n"
              << "  --quiet            Only print errors\n";
}

int main(int argc, char** argv) {
    std::string input_path, config_path, output_path = "out.png";
    std::string debug_dir, log_path;
    int bits = 0;            // 0 = auto
    double exposure_us = 1000.0;
    bool quiet = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* opt) -> std::string {
            if (i + 1 >= argc) { std::cerr << "Missing value for " << opt << "\n"; std::exit(2); }
            return argv[++i];
        };
        if      (a == "--input")    input_path = next("--input");
        else if (a == "--config")   config_path = next("--config");
        else if (a == "--output")   output_path = next("--output");
        else if (a == "--bits")     bits = std::atoi(next("--bits").c_str());
        else if (a == "--exposure") exposure_us = std::atof(next("--exposure").c_str());
        else if (a == "--debug")    debug_dir = next("--debug");
        else if (a == "--log")      log_path = next("--log");
        else if (a == "--quiet")    quiet = true;
        else if (a == "-h" || a == "--help") { print_usage(argv[0]); return 0; }
        else { std::cerr << "Unknown option: " << a << "\n"; print_usage(argv[0]); return 2; }
    }

    if (input_path.empty()) { print_usage(argv[0]); return 2; }

    if (!log_path.empty()) Logger::instance().set_file(log_path);
    if (quiet) Logger::instance().set_level(LogLevel::Error);

    // 1. Load raw image (auto-detect bit depth).
    BitDepthConfig bd;
    cv::Mat raw = load_image(input_path, bd);
    if (raw.empty()) {
        std::cerr << "ERROR: failed to load input image: " << input_path << "\n";
        return 1;
    }
    // Pipeline expects single-channel 16-bit Bayer raw. Convert multi-channel
    // inputs to grayscale and 8-bit inputs to 16-bit container (low-aligned,
    // preserving the effective bit depth).
    if (raw.channels() == 3) {
        cv::Mat gray;
        cv::cvtColor(raw, gray, cv::COLOR_BGR2GRAY);
        raw = gray;
    } else if (raw.channels() == 4) {
        cv::Mat gray;
        cv::cvtColor(raw, gray, cv::COLOR_BGRA2GRAY);
        raw = gray;
    }
    if (raw.depth() == CV_8U) {
        // Promote to 16-bit container, low-aligned (value-preserving).
        cv::Mat r16;
        raw.convertTo(r16, CV_16U);
        raw = r16;
        bd.container_bits = 16;
    }
    if (bits > 0) {
        bd.effective_bits = bits;
        bd.container_bits = (bits <= 8) ? 16 : 16; // always 16-bit container
        bd.low_aligned = true;
    }
    std::cout << "Input: " << input_path << " " << raw.cols << "x" << raw.rows
              << " ch=" << raw.channels() << " " << bd.to_string() << "\n";

    // 2. Build session + load config.
    SessionConfig session;
    session.exposure_us.store(exposure_us);
    if (!config_path.empty()) {
        TomlLoadResult lr = LoadFromTOML(config_path, session.calib, bd, &session);
        if (!lr.ok) {
            std::cerr << "WARN: TOML load reported issues: " << lr.error << "\n";
        }
        std::cout << "Config: " << config_path
                  << " (scm=" << lr.scm_loaded
                  << " cc=" << lr.color_char_loaded
                  << " qc=" << lr.quick_calib_loaded
                  << " lsc=" << lr.lsc_loaded << ")\n";
    }

    // 3. Build pipeline and apply session.
    Pipeline pipeline;
    pipeline.apply_session(session);

    // 4. Pre-flight check.
    PreflightReport pf = pipeline.preflight();
    if (!pf.ok) {
        std::cerr << "ERROR: preflight blockers:\n";
        for (const auto& b : pf.blockers) std::cerr << "  - " << b << "\n";
        return 1;
    }
    for (const auto& w : pf.warnings) std::cout << "WARN: " << w << "\n";

    // 5. Run.
    NodeContext ctx;
    ctx.bit_depth = bd;
    ctx.exposure_us = exposure_us;
    ctx.pool = nullptr;
    ctx.debug_dir = debug_dir;
    ctx.debug_enabled = !debug_dir.empty();

    cv::Mat output;
    auto t0 = std::chrono::steady_clock::now();
    PipelineStats stats = pipeline.run(raw, output, ctx);
    auto t1 = std::chrono::steady_clock::now();

    if (!stats.success) {
        std::cerr << "ERROR: pipeline failed: " << stats.last_error << "\n";
        return 1;
    }

    // 6. Save output.
    if (!save_image(output_path, output)) {
        std::cerr << "ERROR: failed to write output: " << output_path << "\n";
        return 1;
    }

    std::cout << "Output: " << output_path << " " << output.cols << "x" << output.rows
              << " type=" << output.type() << "\n";
    std::cout << "Pipeline OK. total=" << stats.total_ms << "ms"
              << " (wall=" << std::chrono::duration<double, std::milli>(t1 - t0).count() << "ms)\n";
    std::cout << "Per-node:\n";
    const auto& nodes = pipeline.nodes();
    for (size_t i = 0; i < stats.per_node.size() && i < nodes.size(); ++i) {
        // per_node only contains executed (non-bypassed) nodes; align by id_name.
        std::cout << "  " << stats.per_node[i].elapsed_ms << "ms\n";
    }
    if (ctx.debug_enabled) {
        std::cout << "Debug dumps written to: " << debug_dir << "\n";
    }
    return 0;
}
