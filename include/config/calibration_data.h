// calibration_data.h - Unified calibration data pack.
//
// Aggregates the three calibration sources (see docs chapters 2, 6):
//   * SCMResults       - system calibration (dark signal, noise, full well)
//   * ColorCharResults - color characterization (WB + CCM, atomic pair)
//   * QuickCalibResults- quick calibration (WB + CCM + gamma)
//
// Loading is atomic: ColorChar must carry BOTH wb_gains and ccm_matrix or the
// load is rejected (docs 28.3). Same for QuickCalib.
#pragma once

#include <opencv2/core.hpp>
#include <string>
#include <vector>

namespace isp {

// ---- SCM (System Calibration Module) results ----------------------------
struct SCMResults {
    bool valid = false;
    double dark_signal_dn = 0.0;                 // optical black level (DN)
    double dark_current_e_per_sec = 0.0;         // dark current (e-/s)
    double system_gain_dn_per_e = 0.0;           // system gain (DN/e-)
    double dark_noise_dn = 0.0;                  // dark noise stddev (DN)
    double full_well_capacity_dn = 0.0;          // full well in DN (= Max_DN)
    int    dynamic_range_bits = 12;              // effective dynamic range
    // 2D dark map (DSNU) for N0 advanced subtraction (docs 18.1). Empty=off.
    cv::Mat dark_map_2d;                         // CV_16S, same size as raw
};

// ---- Color Characterization results -------------------------------------
struct ColorCharResults {
    bool valid = false;
    double wb_r_gain = 1.0;
    double wb_g_gain = 1.0;
    double wb_b_gain = 1.0;
    cv::Matx33d ccm_matrix = cv::Matx33d::eye(); // 3x3 color correction matrix
    cv::Vec3d   ccm_offset = {0, 0, 0};          // post-CCM offset
    double color_temp_k = 6500.0;                // color temperature (Kelvin)

    // Atomic load guard: returns true only if both WB and CCM are present.
    bool complete() const {
        return wb_r_gain > 0.0 && wb_g_gain > 0.0 && wb_b_gain > 0.0;
    }
};

// ---- Quick Calibration results ------------------------------------------
struct QuickCalibResults {
    bool valid = false;
    double wb_r_gain = 1.0;
    double wb_g_gain = 1.0;
    double wb_b_gain = 1.0;
    cv::Matx33d ccm_matrix = cv::Matx33d::eye();
    cv::Vec3d   ccm_offset = {0, 0, 0};
    double gamma = 2.2;

    bool complete() const {
        return wb_r_gain > 0.0 && wb_g_gain > 0.0 && wb_b_gain > 0.0 && gamma > 0.0;
    }
};

// ---- LSC / PRNU calibration ---------------------------------------------
struct LSCResults {
    bool valid = false;
    cv::Mat gain_map;          // CV_32F, per-pixel gain (>=1.0 center, larger edges)
    cv::Mat prnu_map;          // CV_32F, high-frequency per-pixel gain
};

// ---- Dead pixel map ------------------------------------------------------
struct DeadPixelMap {
    bool valid = false;
    std::vector<cv::Point> bad_pixels;  // static bad pixel coordinates
};

// ---- Unified pack --------------------------------------------------------
struct CalibrationDataPack {
    SCMResults        scm;
    ColorCharResults  color_char;
    QuickCalibResults quick_calib;
    LSCResults        lsc;
    DeadPixelMap      dpc;

    // Reset everything to invalid defaults.
    void reset();
};

} // namespace isp
