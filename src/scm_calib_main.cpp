// scm_calib_main.cpp - Standalone SCM/LSC/DPC calibration CLI.
//
// Runs EMVA 1288 SCM calibration (and optionally LSC + DPC) from a directory
// of dark/bright frames organised as:
//   <root>/dark/exp_<us>us/*.png
//   <root>/bright/exp_<us>us/*.png
//   <root>/flat/*.png      (optional, for LSC)
//
// Output: writes a TOML config + a JSON report to the output directory.
//
// Usage:
//   scm_calib --root <images_dir> --bits 12 --out <output_dir>
//             [--flat <flat_dir>] [--dpc-thresh 6.0] [--log <file>]
#include "calib/scm_calib.h"
#include "calib/lsc_calib.h"
#include "calib/dpc_calib.h"
#include "config/session_config.h"
#include "config/toml_io.h"
#include "utils/logger.h"

#include <opencv2/imgcodecs.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <regex>
#include <string>

namespace fs = std::filesystem;
using namespace isp;
using namespace isp::calib;

static void print_usage(const char* exe) {
    std::cerr << "Usage: " << exe << " --root <images_dir> [options]\n"
              << "Options:\n"
              << "  --root <dir>       Root dir containing dark/ and bright/ subdirs\n"
              << "  --bits <N>         Effective bit depth (default: 12)\n"
              << "  --out <dir>        Output dir for TOML + report (default: calib_out)\n"
              << "  --flat <dir>       Flat-field dir (for LSC, optional)\n"
              << "  --dpc-thresh <k>   DPC deviation multiplier (default: 6.0)\n"
              << "  --log <file>       Write log to file\n"
              << "  --quiet            Only print errors\n";
}

// Parse "exp_<us>us" directory names to extract exposure in microseconds.
static bool parse_exposure_us(const std::string& dirname, double& us) {
    std::regex re("exp_(\\d+)us", std::regex::icase);
    std::smatch m;
    if (std::regex_search(dirname, m, re)) {
        us = std::stod(m[1].str());
        return us > 0.0;
    }
    return false;
}

int main(int argc, char** argv) {
    std::string root_dir, out_dir = "calib_out", flat_dir, log_path;
    int bits = 12;
    double dpc_thresh = 6.0;
    bool quiet = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](const char* opt) -> std::string {
            if (i + 1 >= argc) { std::cerr << "Missing value for " << opt << "\n"; std::exit(2); }
            return argv[++i];
        };
        if      (a == "--root")      root_dir = next("--root");
        else if (a == "--bits")      bits = std::atoi(next("--bits").c_str());
        else if (a == "--out")       out_dir = next("--out");
        else if (a == "--flat")      flat_dir = next("--flat");
        else if (a == "--dpc-thresh") dpc_thresh = std::atof(next("--dpc-thresh").c_str());
        else if (a == "--log")       log_path = next("--log");
        else if (a == "--quiet")     quiet = true;
        else if (a == "-h" || a == "--help") { print_usage(argv[0]); return 0; }
        else { std::cerr << "Unknown option: " << a << "\n"; print_usage(argv[0]); return 2; }
    }

    if (root_dir.empty()) { print_usage(argv[0]); return 2; }
    if (!log_path.empty()) Logger::instance().set_file(log_path);
    if (quiet) Logger::instance().set_level(LogLevel::Error);

    // ---- Discover exposure groups ---------------------------------------
    std::string dark_root = (fs::path(root_dir) / "dark").string();
    std::string bright_root = (fs::path(root_dir) / "bright").string();
    if (!fs::exists(dark_root) || !fs::exists(bright_root)) {
        std::cerr << "ERROR: expected " << dark_root << " and " << bright_root << "\n";
        return 1;
    }

    SCMCalibInput scm_in;
    scm_in.bit_depth.effective_bits = bits;
    scm_in.bit_depth.container_bits = (bits <= 8) ? 8 : 16;
    scm_in.bit_depth.low_aligned = true;

    // Enumerate exposure subdirectories under dark/ and bright/.
    std::map<double, std::pair<std::string, std::string>> exp_dirs;
    for (auto& e : fs::directory_iterator(dark_root)) {
        if (!e.is_directory()) continue;
        double us;
        if (!parse_exposure_us(e.path().filename().string(), us)) continue;
        exp_dirs[us].first = e.path().string();
    }
    for (auto& e : fs::directory_iterator(bright_root)) {
        if (!e.is_directory()) continue;
        double us;
        if (!parse_exposure_us(e.path().filename().string(), us)) continue;
        exp_dirs[us].second = e.path().string();
    }

    for (const auto& kv : exp_dirs) {
        ExposureGroup g;
        g.exposure_us = kv.first;
        if (!kv.second.first.empty())  g.dark_files  = list_image_files(kv.second.first);
        if (!kv.second.second.empty()) g.bright_files = list_image_files(kv.second.second);
        if (g.dark_files.size() >= 4 && g.bright_files.size() >= 4) {
            scm_in.groups.push_back(g);
            std::cout << "Group " << g.exposure_us << "us: "
                      << g.dark_files.size() << " dark, "
                      << g.bright_files.size() << " bright\n";
        }
    }

    if (scm_in.groups.size() < 2) {
        std::cerr << "ERROR: need >=2 exposure groups with >=4 dark and >=4 bright each\n";
        return 1;
    }

    fs::create_directories(out_dir);

    // ---- 1. SCM calibration ---------------------------------------------
    auto t0 = std::chrono::steady_clock::now();
    SCMCalibReport sr = run_scm_calibration(scm_in);
    auto t1 = std::chrono::steady_clock::now();
    if (!sr.ok) {
        std::cerr << "ERROR: SCM calibration failed: " << sr.error << "\n";
        return 1;
    }
    std::cout << "\n=== SCM Calibration Results ===\n"
              << "  dark_offset_dn       = " << sr.dark_offset_dn << " DN\n"
              << "  dark_current_e/s     = " << sr.dark_current_e_per_s << " e-/s\n"
              << "  system_gain_dn/e     = " << sr.system_gain_dn_per_e << " DN/e-\n"
              << "  dark_noise_dn        = " << sr.results.dark_noise_dn << " DN\n"
              << "  full_well_capacity   = " << sr.results.full_well_capacity_dn << " DN\n"
              << "  dynamic_range        = " << sr.results.dynamic_range_bits << " bits\n"
              << "  elapsed              = "
              << std::chrono::duration<double, std::milli>(t1 - t0).count() << " ms\n";

    // Save 2D dark map.
    if (!sr.results.dark_map_2d.empty()) {
        std::string dm_path = (fs::path(out_dir) / "dark_map.png").string();
        cv::imwrite(dm_path, sr.results.dark_map_2d);
        std::cout << "  dark_map             = " << dm_path << "\n";
    }

    // ---- 2. DPC calibration (uses SCM dark_noise) -----------------------
    DPCCalibInput dpc_in;
    dpc_in.dark_noise_dn = sr.results.dark_noise_dn;
    dpc_in.threshold_k = dpc_thresh;
    // Use the shortest-exposure dark frames for dead-pixel detection.
    dpc_in.dark_files = scm_in.groups.front().dark_files;

    DPCCalibReport dr = run_dpc_calibration(dpc_in);
    if (dr.ok) {
        std::cout << "\n=== DPC Calibration Results ===\n"
                  << "  total bad pixels     = " << dr.total_bad << "\n"
                  << "    hot  (bright)      = " << dr.hot_pixels << "\n"
                  << "    dead (dark)        = " << dr.dead_pixels << "\n"
                  << "    noisy              = " << dr.noisy_pixels << "\n";
    } else {
        std::cerr << "WARN: DPC calibration failed: " << dr.error << "\n";
    }

    // ---- 3. LSC calibration (optional, requires flat dir) ---------------
    LSCCalibReport lr;
    if (!flat_dir.empty() && fs::exists(flat_dir)) {
        LSCCalibInput lsc_in;
        lsc_in.flat_field_files = list_image_files(flat_dir);
        if (lsc_in.flat_field_files.size() >= 4) {
            lr = run_lsc_calibration(lsc_in);
            if (lr.ok) {
                std::cout << "\n=== LSC Calibration Results ===\n"
                          << "  flat_mean            = " << lr.flat_mean << " DN\n";
                std::string gm = (fs::path(out_dir) / "lsc_gain_map.png").string();
                cv::Mat gm8;
                lr.results.gain_map.convertTo(gm8, CV_8U, 255.0);
                cv::imwrite(gm, gm8);
                std::cout << "  gain_map             = " << gm << "\n";
            } else {
                std::cerr << "WARN: LSC calibration failed: " << lr.error << "\n";
            }
        }
    }

    // ---- 4. Save TOML config + apply to session -------------------------
    SessionConfig session;
    session.bit_depth = scm_in.bit_depth;
    session.merge_scm(sr.results);
    if (dr.ok && dr.results.valid) session.calib.dpc = dr.results;
    if (lr.ok) session.calib.lsc = lr.results;

    std::string toml_path = (fs::path(out_dir) / "pipeline_session.toml").string();
    if (SaveToTOML(toml_path, session.calib, session.bit_depth, &session)) {
        std::cout << "\nTOML config written to: " << toml_path << "\n";
    } else {
        std::cerr << "ERROR: failed to write TOML\n";
        return 1;
    }

    std::cout << "\nDone. Use this config with:\n"
              << "  isp_run --input <raw.png> --config " << toml_path
              << " --bits " << bits << "\n";
    return 0;
}
