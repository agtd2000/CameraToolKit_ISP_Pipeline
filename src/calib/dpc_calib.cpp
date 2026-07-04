// dpc_calib.cpp - Static dead-pixel detection implementation.
#include "calib/dpc_calib.h"
#include "utils/image_io.h"
#include "utils/logger.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>

namespace isp {
namespace calib {

namespace {

// Per-pixel temporal mean and stddev across a dark-frame stack.
void temporal_stats(const std::vector<cv::Mat>& stack,
                    cv::Mat& mean, cv::Mat& stddev) {
    mean = cv::Mat::zeros(stack[0].size(), CV_64F);
    cv::Mat m2 = cv::Mat::zeros(stack[0].size(), CV_64F);
    for (const auto& m : stack) {
        cv::Mat f;
        m.convertTo(f, CV_64F);
        mean += f;
        m2 += f.mul(f);
    }
    double n = static_cast<double>(stack.size());
    mean /= n;
    // var = E[x^2] - E[x]^2
    cv::Mat var = m2 / n - mean.mul(mean);
    cv::sqrt(cv::max(var, 0.0), stddev);
}

} // namespace

DPCCalibReport run_dpc_calibration(const DPCCalibInput& input) {
    DPCCalibReport rep;
    if (input.dark_files.size() < 10) {
        rep.error = "need >=10 dark frames for robust dead-pixel detection";
        return rep;
    }
    if (input.dark_noise_dn <= 0.0) {
        rep.error = "dark_noise_dn must be > 0 (run SCM calib first)";
        return rep;
    }

    // Load dark stack.
    std::vector<cv::Mat> stack;
    BitDepthConfig bd;
    stack.reserve(input.dark_files.size());
    cv::Size size;
    for (const auto& f : input.dark_files) {
        cv::Mat m = load_image(f, bd);
        if (m.empty()) { rep.error = "failed to load " + f; return rep; }
        if (m.depth() != CV_16U) {
            rep.error = "dark frames must be 16-bit: " + f;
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
            rep.error = "dark frames must be single-channel after convert: " + f;
            return rep;
        }
        if (stack.empty()) size = m.size();
        else if (m.size() != size) {
            rep.error = "size mismatch in dark stack: " + f;
            return rep;
        }
        stack.push_back(m);
    }

    // Per-pixel temporal mean and stddev.
    cv::Mat mean, stddev;
    temporal_stats(stack, mean, stddev);

    // Median stddev (robust central tendency) for noisy-pixel flagging.
    double med_std;
    {
        std::vector<double> vals;
        vals.reserve(mean.total());
        for (int y = 0; y < stddev.rows; ++y)
            for (int x = 0; x < stddev.cols; ++x)
                vals.push_back(stddev.at<double>(y, x));
        std::sort(vals.begin(), vals.end());
        med_std = vals[vals.size() / 2];
    }

    const int H = mean.rows, W = mean.cols;
    const double thresh = input.threshold_k * input.dark_noise_dn;
    const int dy8[8] = {-2, -2, -2,  0, 0,  2, 2, 2};
    const int dx8[8] = {-2,  0,  2, -2, 2, -2, 0, 2};

    // Scan interior pixels (2-px border for stride-2 same-phase neighbors).
    for (int y = 2; y < H - 2; ++y) {
        const double* pm = mean.ptr<double>(y);
        const double* ps = stddev.ptr<double>(y);
        for (int x = 2; x < W - 2; ++x) {
            const double v = pm[x];

            // Same-phase 8-neighborhood median (stride 2).
            double nbrs[8];
            for (int i = 0; i < 8; ++i) {
                nbrs[i] = mean.at<double>(y + dy8[i], x + dx8[i]);
            }
            std::nth_element(nbrs, nbrs + 3, nbrs + 8);
            const double med = nbrs[3];

            const double dev = std::fabs(v - med);
            bool is_bad = false;

            // Hot/dead pixel: large deviation from neighbors.
            if (dev > thresh) {
                is_bad = true;
                if (v > med) ++rep.hot_pixels;
                else         ++rep.dead_pixels;
            }
            // Noisy pixel: temporal stddev far exceeds the median.
            else if (input.flag_noisy_pixels &&
                     ps[x] > input.threshold_k * med_std &&
                     ps[x] > input.dark_noise_dn) {
                is_bad = true;
                ++rep.noisy_pixels;
            }

            if (is_bad) {
                rep.results.bad_pixels.emplace_back(x, y);
            }
        }
    }

    rep.total_bad = static_cast<int>(rep.results.bad_pixels.size());
    rep.results.valid = !rep.results.bad_pixels.empty();
    rep.ok = true;

    ISP_LOG_INFO << "DPC calib OK: " << rep.total_bad << " bad pixels ("
                 << rep.hot_pixels << " hot, "
                 << rep.dead_pixels << " dead, "
                 << rep.noisy_pixels << " noisy)";
    return rep;
}

} // namespace calib
} // namespace isp
