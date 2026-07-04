// debug_dump.cpp - Intermediate image dumping & stats.
#include "utils/debug_dump.h"
#include "utils/image_io.h"
#include "utils/logger.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace isp {

ImageStats compute_stats(const cv::Mat& img) {
    ImageStats st;
    if (img.empty()) return st;
    cv::minMaxLoc(img.reshape(1), &st.min_val, &st.max_val);
    cv::meanStdDev(img, st.mean, st.stddev);
    return st;
}

std::string format_stats(const std::string& tag, const cv::Mat& img,
                         const ImageStats& st, const BitDepthConfig& bd) {
    std::ostringstream ss;
    ss << "tag=" << tag
       << " size=" << img.cols << "x" << img.rows
       << " channels=" << img.channels()
       << " depth=" << img.depth()
       << " bit_depth=" << bd.to_string()
       << " min=" << st.min_val << " max=" << st.max_val
       << " mean=" << st.mean
       << " stddev=" << st.stddev;
    return ss.str();
}

void dump_image(const cv::Mat& img, const std::string& dir,
                const std::string& tag, const BitDepthConfig& bd) {
    if (dir.empty() || img.empty()) return;
    try {
        std::filesystem::create_directories(dir);
    } catch (...) {}

    std::string base = dir + "/" + tag;
    std::string img_path = base + ".png";
    if (!cv::imwrite(img_path, img)) {
        ISP_LOG_WARN << "dump_image: imwrite failed for " << img_path;
    }

    ImageStats st = compute_stats(img);
    std::ofstream f(base + ".txt");
    if (f) f << format_stats(tag, img, st, bd) << "\n";
}

} // namespace isp
