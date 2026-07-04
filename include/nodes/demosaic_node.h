// demosaic_node.h - N4 Demosaicing (Bayer -> RGB) + chroma denoise.
//
// Input : N3 single-channel 16-bit Bayer image.
// Output: 16-bit 3-channel linear RGB.
// Default algorithm: Edge-Aware (docs 23.1, tier 2). Includes a lightweight
// False Color Suppression pass (docs 23.2). Reuses work buffers (no per-frame
// dynamic new inside the hot path).
#pragma once

#include "core/image_node.h"
#include <atomic>

namespace isp {

enum class BayerPattern : int {
    BGGR = 0,
    GBRG,
    RGGB,
    GRBG
};

enum class DemosaicAlgo : int {
    Bilinear = 0,   // tier 1, fast
    EdgeAware = 1,  // tier 2, default
    AHD = 2         // tier 3, highest quality (OpenCV fallback)
};

class DemosaicNode : public ImageNode {
public:
    DemosaicNode() : ImageNode(NodeId::N4_Demosaic) {}

    const char* name() const override { return "Demosaic (Bayer -> RGB)"; }
    const char* short_name() const override { return "Demosaic"; }

    void SetBayerPattern(BayerPattern p);
    void SetAlgorithm(DemosaicAlgo a);
    void EnableFCS(bool on);        // false color suppression
    BayerPattern pattern() const { return static_cast<BayerPattern>(pattern_.load()); }

    NodeResult process(const cv::Mat& in, cv::Mat& out,
                       const NodeContext& ctx) override;

private:
    std::atomic<int> pattern_{static_cast<int>(BayerPattern::RGGB)};
    std::atomic<int> algo_{static_cast<int>(DemosaicAlgo::EdgeAware)};
    std::atomic<bool> fcs_on_{true};
    cv::Mat work_rgb_;   // reused buffer
};

} // namespace isp
