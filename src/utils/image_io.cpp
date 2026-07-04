// image_io.cpp - Image loading / saving with bit-depth awareness.
#include "utils/image_io.h"
#include "utils/logger.h"

#include <opencv2/imgcodecs.hpp>

namespace isp {

int infer_effective_bits(const cv::Mat& img16u) {
    if (img16u.empty()) return 12;
    double mn, mx;
    cv::minMaxLoc(img16u, &mn, &mx);
    int maxval = static_cast<int>(mx);
    if (maxval <= 0) return 8;
    int bits = 1;
    while ((1 << bits) - 1 < maxval && bits < 16) ++bits;
    return bits;
}

cv::Mat load_image(const std::string& path, BitDepthConfig& bd) {
    // IMREAD_UNCHANGED preserves 16-bit / channels.
    cv::Mat img = cv::imread(path, cv::IMREAD_UNCHANGED);
    if (img.empty()) {
        ISP_LOG_ERROR << "Failed to load image: " << path;
        bd = make_bit_depth(12);
        return img;
    }

    if (img.depth() == CV_16U) {
        bd.container_bits = 16;
        bd.effective_bits = infer_effective_bits(img);
        bd.low_aligned = true;
    } else if (img.depth() == CV_8U) {
        bd.container_bits = 8;
        bd.effective_bits = 8;
        bd.low_aligned = true;
    } else {
        ISP_LOG_WARN << "Unsupported depth in " << path
                     << ", converting to 16U";
        cv::Mat tmp;
        img.convertTo(tmp, CV_16U);
        img = tmp;
        bd.container_bits = 16;
        bd.effective_bits = infer_effective_bits(img);
        bd.low_aligned = true;
    }
    ISP_LOG_DEBUG << "Loaded " << path << " as " << bd.to_string()
                  << " channels=" << img.channels();
    return img;
}

bool save_image(const std::string& path, const cv::Mat& img) {
    std::vector<int> params;
    if (img.depth() == CV_16U) {
        params = {cv::IMWRITE_PNG_COMPRESSION, 3};
    }
    bool ok = cv::imwrite(path, img, params);
    if (!ok) ISP_LOG_ERROR << "Failed to write image: " << path;
    return ok;
}

} // namespace isp
