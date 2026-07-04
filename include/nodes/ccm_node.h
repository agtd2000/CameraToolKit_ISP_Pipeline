// ccm_node.h - N6 Color Correction Matrix.
//
// Input : N5 16-bit 3-channel linear RGB (white-balanced).
// Output: 16-bit 3-channel linear RGB in standard color space.
// Operation: out = CCM * in + offset, with saturate_cast clamping (docs 5.3).
// Includes matrix normalization pre-check (docs 15.1): each row sum ~1.0.
#pragma once

#include "core/image_node.h"
#include <mutex>

namespace isp {

class CCMNode : public ImageNode {
public:
    CCMNode() : ImageNode(NodeId::N6_CCM) {}

    const char* name() const override { return "CCM (Color Correction Matrix)"; }
    const char* short_name() const override { return "CCM"; }

    void SetMatrix(const cv::Matx33d& m);
    void SetOffset(const cv::Vec3d& o);
    // Validate: row sums within tolerance of 1.0 (docs 15.1). Returns false
    // and fills `reason` if the matrix is degenerate.
    bool ValidateMatrix(std::string& reason) const;

    bool data_ready() const override;

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    mutable std::mutex pm_;
    cv::Matx33d matrix_ = cv::Matx33d::eye();
    cv::Vec3d offset_ = {0, 0, 0};
    bool has_matrix_ = false;
};

} // namespace isp
