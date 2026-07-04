// white_balance_node.h - N5 White Balance.
//
// Input : N4 16-bit 3-channel linear RGB.
// Output: 16-bit 3-channel linear RGB with per-channel gains applied.
// Must execute BEFORE CCM (docs 5.3).
#pragma once

#include "core/image_node.h"
#include <mutex>

namespace isp {

class WhiteBalanceNode : public ImageNode {
public:
    WhiteBalanceNode() : ImageNode(NodeId::N5_WB) {}

    const char* name() const override { return "WhiteBalance"; }
    const char* short_name() const override { return "WB"; }

    void SetGains(double r, double g, double b);
    void SetGains(const cv::Vec3f& gains);
    cv::Vec3f gains() const;

    bool data_ready() const override;

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    mutable std::mutex pm_;
    cv::Vec3f gains_{1.f, 1.f, 1.f};
    bool has_gains_ = false;
};

} // namespace isp
