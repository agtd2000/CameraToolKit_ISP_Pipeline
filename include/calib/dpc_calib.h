// dpc_calib.h - Static dead-pixel detection from dark-frame stacks.
//
// Detects pixels that consistently deviate from their same-phase neighbors
// across many dark frames. Such pixels are either always-hot (sticky) or
// always-dead and should be permanently repaired by N1 (DPC).
//
// Algorithm:
//   1. Stack N dark frames, compute per-pixel temporal mean and stddev.
//   2. For each pixel, compare against the median of its 8 same-phase
//      neighbors (stride 2 in Bayer space).
//   3. Flag a pixel as bad if |mean - nbr_median| > k * dark_noise_dn AND
//      its temporal stddev is an outlier (sticky pixels have low stddev,
//      always-dead pixels have near-zero signal).
//   4. Optionally also flag pixels whose stddev exceeds k * median_stddev
//      (excessively noisy pixels).
//
// Output: DeadPixelMap.bad_pixels (list of cv::Point coordinates).
#pragma once

#include "config/calibration_data.h"
#include <string>
#include <vector>

namespace isp {
namespace calib {

struct DPCCalibInput {
    std::vector<std::string> dark_files;   // >=20 frames recommended
    double dark_noise_dn = 0.0;            // from SCM (spatial stddev)
    double threshold_k = 6.0;              // deviation multiplier
    bool flag_noisy_pixels = true;         // also flag high-stddev pixels
};

struct DPCCalibReport {
    bool ok = false;
    std::string error;
    DeadPixelMap results;                  // bad_pixels populated on success
    int total_bad = 0;
    int hot_pixels = 0;                    // brighter than neighbors
    int dead_pixels = 0;                   // darker than neighbors
    int noisy_pixels = 0;                  // excess temporal stddev
};

DPCCalibReport run_dpc_calibration(const DPCCalibInput& input);

} // namespace calib
} // namespace isp
