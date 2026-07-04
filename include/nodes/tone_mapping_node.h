// tone_mapping_node.h - N7 Tone Mapping (dynamic range mapping).
//
// Input : N6 16-bit 3-channel linear RGB (range up to full_well / Max_DN).
// Output: 8-bit 3-channel linear RGB.
// Operation: pre-check with cv::threshold(THRESH_TRUNC) to prevent ADC
// overflow breaking the mapping, then linear scale to [0,255].
// NOTE: This node does NOT apply gamma. Gamma is N8 (docs 19.1).
#pragma once

#include "core/image_node.h"
#include <mutex>

namespace isp {

class ToneMappingNode : public ImageNode {
public:
    ToneMappingNode() : ImageNode(NodeId::N7_ToneMapping) {}

    const char* name() const override { return "Tone Mapping (Range -> 8-bit)"; }
    const char* short_name() const override { return "TM"; }

    // Set the input full-scale DN (e.g. full_well_capacity_dn or Max_DN).
    void SetInputRange(double max_dn);
    double input_range() const;

    bool data_ready() const override;

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    mutable std::mutex pm_;
    double max_dn_ = 4095.0;  // default 12-bit
    bool has_range_ = false;
};

} // namespace isp
