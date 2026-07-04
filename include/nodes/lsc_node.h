// lsc_node.h - N2 Lens Shading Correction + PRNU.
//
// Input : N1 output (16-bit linear raw).
// Output: 16-bit linear raw, luminance uniformized.
// Two components (docs 18.2):
//   * macro shading (LSC) : low-frequency gain map
//   * micro PRNU          : high-frequency per-pixel gain
// Combined gain = lsc_gain * prnu_gain, applied per pixel.
#pragma once

#include "core/image_node.h"
#include <atomic>

namespace isp {

class LSCNode : public ImageNode {
public:
    LSCNode() : ImageNode(NodeId::N2_LSC) {}

    const char* name() const override { return "LSC (Lens Shading + PRNU)"; }
    const char* short_name() const override { return "LSC"; }

    void SetGainMap(const cv::Mat& gain_map);    // CV_32F, >=1.0
    void SetPRNUMap(const cv::Mat& prnu_map);    // CV_32F

    bool data_ready() const override;

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    mutable std::mutex pm_;
    cv::Mat gain_map_;      // CV_32F
    cv::Mat prnu_map_;      // CV_32F
    cv::Mat combined_;      // CV_32F (cached product)
    std::atomic<bool> has_gain_{false};
};

} // namespace isp
