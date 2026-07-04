// lsc_calib.h - LSC + PRNU calibration from flat-field images.
//
// Generates a per-pixel gain map from uniform-illumination flat-field frames
// that have already been preprocessed by N0 (OB) and N1 (DPC). The gain map
// corrects both low-frequency lens shading (LSC) and high-frequency pixel
// response non-uniformity (PRNU) per docs 18.2.
//
// Algorithm:
//   * average : temporal mean of all flat frames (denoised).
//   * gain    : target_mean / pixel_value, clipped to [0.5, 2.0].
//   * lsc     : Gaussian-blurred gain (low-frequency macro shading).
//   * prnu    : gain / lsc (high-frequency micro PRNU).
//
// Both maps are stored; N2 applies the combined product at runtime.
#pragma once

#include "config/calibration_data.h"
#include <string>
#include <vector>

namespace isp {
namespace calib {

struct LSCCalibInput {
    std::vector<std::string> flat_field_files; // preprocessed by N0+N1
    double gaussian_sigma = 50.0;              // LSC/PRNU separation scale
    double gain_clip_min = 0.5;
    double gain_clip_max = 2.0;
};

struct LSCCalibReport {
    bool ok = false;
    std::string error;
    LSCResults results;     // gain_map + prnu_map populated on success
    double flat_mean = 0.0; // mean of the averaged flat field
};

LSCCalibReport run_lsc_calibration(const LSCCalibInput& input);

} // namespace calib
} // namespace isp
