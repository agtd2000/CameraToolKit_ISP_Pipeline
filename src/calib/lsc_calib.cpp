// lsc_calib.cpp - LSC + PRNU calibration implementation.
#include "calib/lsc_calib.h"
#include "utils/image_io.h"
#include "utils/logger.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>

namespace isp {
namespace calib {

namespace {

// Temporal mean of a stack (denoised flat field).
cv::Mat temporal_mean(const std::vector<cv::Mat>& stack) {
    cv::Mat acc = cv::Mat::zeros(stack[0].size(), CV_64F);
    for (const auto& m : stack) {
        cv::Mat f;
        m.convertTo(f, CV_64F);
        acc += f;
    }
    acc /= static_cast<double>(stack.size());
    return acc;
}

} // namespace

LSCCalibReport run_lsc_calibration(const LSCCalibInput& input) {
    LSCCalibReport rep;
    if (input.flat_field_files.size() < 4) {
        rep.error = "need >=4 flat-field frames";
        return rep;
    }
    if (input.gaussian_sigma <= 0.0) {
        rep.error = "gaussian_sigma must be positive";
        return rep;
    }

    // Load the preprocessed flat-field stack.
    std::vector<cv::Mat> stack;
    BitDepthConfig bd;
    stack.reserve(input.flat_field_files.size());
    cv::Size size;
    for (const auto& f : input.flat_field_files) {
        cv::Mat m = load_image(f, bd);
        if (m.empty()) { rep.error = "failed to load " + f; return rep; }
        if (m.depth() != CV_16U) {
            rep.error = "flat field must be 16-bit: " + f;
            return rep;
        }
        // Accept multi-channel images by converting to grayscale.
        if (m.channels() == 3) {
            cv::Mat gray;
            cv::cvtColor(m, gray, cv::COLOR_BGR2GRAY);
            m = gray;
        } else if (m.channels() == 4) {
            cv::Mat gray;
            cv::cvtColor(m, gray, cv::COLOR_BGRA2GRAY);
            m = gray;
        }
        if (m.channels() != 1) {
            rep.error = "flat field must be single-channel after convert: " + f;
            return rep;
        }
        if (stack.empty()) size = m.size();
        else if (m.size() != size) {
            rep.error = "size mismatch in flat-field stack: " + f;
            return rep;
        }
        stack.push_back(m);
    }

    // 1. Temporal mean (denoised flat field).
    cv::Mat flat = temporal_mean(stack);

    // 2. Target mean = spatial mean of the flat field.
    cv::Scalar s = cv::mean(flat);
    double target = s[0];
    rep.flat_mean = target;
    if (target <= 0.0) { rep.error = "flat field is black"; return rep; }

    // 3. Per-pixel gain = target / pixel_value, clipped to [min, max].
    cv::Mat gain = cv::Mat::zeros(flat.size(), CV_32F);
    const int H = flat.rows, W = flat.cols;
    const double clip_min = input.gain_clip_min;
    const double clip_max = input.gain_clip_max;
    #pragma omp parallel for
    for (int y = 0; y < H; ++y) {
        const double* pf = flat.ptr<double>(y);
        float* pg = gain.ptr<float>(y);
        for (int x = 0; x < W; ++x) {
            double v = pf[x];
            double g = (v > 1e-6) ? target / v : 1.0;
            if (g < clip_min) g = clip_min;
            if (g > clip_max) g = clip_max;
            pg[x] = static_cast<float>(g);
        }
    }

    // 4. LSC = Gaussian-blurred gain (low-frequency macro shading).
    cv::Mat lsc;
    int ksize = std::max(3, static_cast<int>(std::round(input.gaussian_sigma * 6)) | 1);
    cv::GaussianBlur(gain, lsc, cv::Size(ksize, ksize), input.gaussian_sigma);

    // 5. PRNU = gain / lsc (high-frequency micro per-pixel response).
    cv::Mat prnu = cv::Mat::zeros(gain.size(), CV_32F);
    #pragma omp parallel for
    for (int y = 0; y < H; ++y) {
        const float* pg = gain.ptr<float>(y);
        const float* pl = lsc.ptr<float>(y);
        float* pp = prnu.ptr<float>(y);
        for (int x = 0; x < W; ++x) {
            double l = pl[x];
            pp[x] = static_cast<float>((l > 1e-6) ? pg[x] / l : 1.0);
        }
    }

    rep.results.gain_map = gain;   // combined gain (used directly by N2)
    rep.results.prnu_map = prnu;   // high-freq component (for reports)
    rep.results.valid = true;
    rep.ok = true;

    ISP_LOG_INFO << "LSC calib OK: flat_mean=" << target
                 << ", sigma=" << input.gaussian_sigma
                 << ", gain range=[" << clip_min << "," << clip_max << "]";
    return rep;
}

} // namespace calib
} // namespace isp
