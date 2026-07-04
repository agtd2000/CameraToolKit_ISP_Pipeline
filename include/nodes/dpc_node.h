// dpc_node.h - N1 Dead Pixel Correction.
//
// Input : N0 output (16-bit linear raw).
// Output: 16-bit linear raw with bad pixels repaired.
// Detection: dynamic threshold from dark_noise_dn (k * noise + offset).
// Repair  : median of 8-neighborhood on the same Bayer phase.
// Static bad pixel map also supported.
#pragma once

#include "core/image_node.h"
#include <atomic>

namespace isp {

class DPCNode : public ImageNode {
public:
    DPCNode() : ImageNode(NodeId::N1_DPC) {}

    const char* name() const override { return "DPC (Dead Pixel Correction)"; }
    const char* short_name() const override { return "DPC"; }

    void SetDarkNoise(double dn);
    void SetThresholdK(double k);          // multiplier (default 6.0)
    void SetBadPixelMap(const std::vector<cv::Point>& pts);

    bool data_ready() const override;

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    mutable std::mutex pm_;
    double dark_noise_dn_ = 0.0;
    double threshold_k_ = 6.0;
    std::vector<cv::Point> static_bad_;
    std::atomic<bool> has_noise_{false};
    std::atomic<bool> has_static_{false};
};

} // namespace isp
