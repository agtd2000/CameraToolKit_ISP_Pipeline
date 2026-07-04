// ob_node.h - N0 Optical Black subtraction.
//
// Input : 16-bit Bayer raw (low-aligned, [0, Max_DN]).
// Output: 16-bit linear raw with dark offset removed.
// Modes (docs 18.1):
//   * scalar : subtract dark_signal_dn + dark_current*exposure
//   * 2D map : subtract per-pixel dark_map_2d (DSNU) + scalar dark_current
// Lower clamp: std::max(0, val).
#pragma once

#include "core/image_node.h"
#include <atomic>

namespace isp {

class OBNode : public ImageNode {
public:
    OBNode() : ImageNode(NodeId::N0_OB) {}

    const char* name() const override { return "OB (Optical Black Subtraction)"; }
    const char* short_name() const override { return "OB"; }

    void SetBlackLevel(double dn);                       // dark_signal_dn
    void SetDarkCurrentCompensation(double e_per_sec,    // dark current
                                    double dn_per_e);    // system gain
    void SetDarkMap(const cv::Mat& dark_map_2d);         // CV_16S DSNU map

    double GetBlackLevel() const;                        // getter for UI

    bool data_ready() const override;

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    mutable std::mutex pm_;
    double black_level_dn_ = 0.0;
    double dark_current_e_per_sec_ = 0.0;
    double system_gain_dn_per_e_ = 0.0;
    cv::Mat dark_map_2d_;        // CV_16S
    std::atomic<bool> data_loaded_{false};
};

} // namespace isp
