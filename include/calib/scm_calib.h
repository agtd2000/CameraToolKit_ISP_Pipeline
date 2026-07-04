// scm_calib.h - SCM (System Calibration Module) based on EMVA 1288.
//
// Computes sensor calibration parameters from a set of dark and bright
// images acquired at multiple exposure times. The results feed N0 (OB),
// N1 (DPC) and N7 (ToneMapping) per docs chapter 2 / 15.2.
//
// EMVA 1288 photon-transfer method:
//   * dark_signal_dn     : mean of the shortest-exposure dark frame (absolute
//                          bias, t_exp -> 0). Does NOT include dark current.
//   * dark_current_dn/s  : slope of dark_mean(t) vs t (linear fit).
//   * dark_current_e/s   : dark_current_dn_per_s / system_gain.
//   * system_gain_dn/e   : slope of temporal-variance vs signal (PTC).
//   * dark_noise_dn      : spatial stddev of the shortest-exposure dark.
//   * full_well_capacity : signal level at which the temporal variance peaks
//                          (or 0.95 * saturation if no peak is found).
//   * dark_map_2d        : per-pixel (dark_short_mean - dark_signal_dn),
//                          i.e. the DSNU residual (CV_16S).
//
// Required input:
//   * >=2 distinct exposure times, each with >=4 dark and >=4 bright frames.
//   * All frames same bit-depth and resolution.
//   * Bright frames must be uniformly lit (flat field) and not saturated.
#pragma once

#include "config/calibration_data.h"
#include "core/bit_depth.h"
#include <string>
#include <vector>

namespace isp {
namespace calib {

// One exposure group: exposure time (microseconds) + file lists.
struct ExposureGroup {
    double exposure_us = 0.0;
    std::vector<std::string> dark_files;   // >=4 recommended
    std::vector<std::string> bright_files; // >=4 recommended
};

// SCM calibration input: >=2 exposure groups.
struct SCMCalibInput {
    std::vector<ExposureGroup> groups;
    BitDepthConfig bit_depth;              // auto-detected if effective_bits=0
};

// SCM calibration report (for logging / UI display).
struct SCMCalibReport {
    bool ok = false;
    std::string error;

    // Per-group measurements (aligned with input.groups).
    std::vector<double> exposure_s;
    std::vector<double> dark_mean_dn;       // temporal mean of dark mean
    std::vector<double> dark_temporal_var;  // mean temporal variance (DN^2)
    std::vector<double> bright_mean_dn;
    std::vector<double> bright_temporal_var;

    // Fit results.
    double dark_offset_dn = 0.0;            // intercept at t=0
    double dark_current_dn_per_s = 0.0;     // slope of dark_mean vs t
    double system_gain_dn_per_e = 0.0;      // slope of var vs signal
    double dark_current_e_per_s = 0.0;      // dark_current_dn_per_s / gain

    // Final SCM results (the struct stored in CalibrationDataPack).
    SCMResults results;
};

// Run the full SCM calibration. Returns a report with results.results valid
// on success. On failure, report.ok is false and report.error is set.
SCMCalibReport run_scm_calibration(const SCMCalibInput& input);

// Convenience: load all PNG/TIFF/BMP files under a directory (non-recursive).
// Returns empty vector on error.
std::vector<std::string> list_image_files(const std::string& dir);

} // namespace calib
} // namespace isp
