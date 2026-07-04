// debug_dump.h - Helpers to dump intermediate pipeline images and stats to
// disk for "black-box" debugging (see docs chapter 29).
#pragma once

#include "core/bit_depth.h"
#include <opencv2/core.hpp>
#include <string>

namespace isp {

// Write `img` to "<dir>/<tag>.png" (16-bit preserved). No-op if dir empty.
// Also writes a "<tag>.txt" with size/type/min/max/mean/stddev.
void dump_image(const cv::Mat& img, const std::string& dir,
                const std::string& tag, const BitDepthConfig& bd);

// Compute min/max/mean/stddev for an image (any depth).
struct ImageStats {
    double min_val = 0, max_val = 0;
    cv::Scalar mean, stddev;
};
ImageStats compute_stats(const cv::Mat& img);

// Format a one-line stats string.
std::string format_stats(const std::string& tag, const cv::Mat& img,
                         const ImageStats& st, const BitDepthConfig& bd);

} // namespace isp
