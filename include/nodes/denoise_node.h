// denoise_node.h - N3 Raw-space denoise.
//
// Input : N2 output (16-bit linear raw, single channel Bayer).
// Output: 16-bit linear raw, denoised.
// Edge-preserving filter applied per Bayer phase to avoid cross-color bleed.
// Strength scales with dark_noise_dn when available (bit-depth agnostic).
#pragma once

#include "core/image_node.h"
#include <atomic>

namespace isp {

class DenoiseNode : public ImageNode {
public:
    DenoiseNode() : ImageNode(NodeId::N3_Denoise) {}

    const char* name() const override { return "Denoise (Raw Space)"; }
    const char* short_name() const override { return "Denoise"; }

    // strength in [0,1]; 0 = bypass, 1 = max smoothing
    void SetStrength(double s);
    void SetDarkNoise(double dn);   // adaptive strength reference

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    mutable std::mutex pm_;
    double strength_ = 0.3;
    double dark_noise_dn_ = 0.0;
};

} // namespace isp
