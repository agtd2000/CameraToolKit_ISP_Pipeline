// image_io.h - Raw / image IO helpers.
//
// Loads 16-bit Bayer raw and 8-bit images, with explicit bit-depth unpacking
// so the pipeline always sees physical DN values (see docs 25.1).
#pragma once

#include "core/bit_depth.h"
#include <opencv2/core.hpp>
#include <string>

namespace isp {

// Load an image file. For 16-bit files, returns CV_16U. For 8-bit, CV_8U.
// `bd` is filled with the detected bit depth (effective bits inferred from
// the max value present when container is 16-bit).
cv::Mat load_image(const std::string& path, BitDepthConfig& bd);

// Save an image. Honors the Mat depth (CV_16U / CV_8U).
bool save_image(const std::string& path, const cv::Mat& img);

// Infer effective bits from the actual max value in a 16-bit image.
int infer_effective_bits(const cv::Mat& img16u);

} // namespace isp
