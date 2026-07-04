// gamma_node.h - N8 Gamma Correction (nonlinear display space).
//
// Input : N7 8-bit 3-channel linear RGB.
// Output: 8-bit 3-channel sRGB image.
// Operation: out = pow(in/255, 1/gamma) * 255, via a precomputed 256-entry LUT
// (fast, branchless). Default gamma = 2.2.
#pragma once

#include "core/image_node.h"
#include <atomic>
#include <array>

namespace isp {

class GammaNode : public ImageNode {
public:
    GammaNode() : ImageNode(NodeId::N8_Gamma) { rebuild_lut(2.2); }

    const char* name() const override { return "Gamma Correction"; }
    const char* short_name() const override { return "Gamma"; }

    void SetGamma(double g);
    double gamma() const { return gamma_.load(); }

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    void rebuild_lut(double g);

    std::atomic<double> gamma_{2.2};
    std::array<uint8_t, 256> lut_{};
    std::mutex lut_mutex_;
};

} // namespace isp
