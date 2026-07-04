// calibration_data.cpp - CalibrationDataPack helpers.
#include "config/calibration_data.h"

namespace isp {

void CalibrationDataPack::reset() {
    scm = SCMResults{};
    color_char = ColorCharResults{};
    quick_calib = QuickCalibResults{};
    lsc = LSCResults{};
    dpc = DeadPixelMap{};
}

} // namespace isp
