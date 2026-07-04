// gamma_node.cpp - N8 Gamma correction via LUT.
#include "nodes/gamma_node.h"
#include "utils/logger.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <chrono>
#include <cmath>

namespace isp {

void GammaNode::rebuild_lut(double g) {
    std::lock_guard<std::mutex> lk(lut_mutex_);
    double inv = 1.0 / std::max(g, 1e-6);
    for (int i = 0; i < 256; ++i) {
        double v = std::pow(i / 255.0, inv) * 255.0;
        int iv = static_cast<int>(std::round(v));
        if (iv < 0) iv = 0;
        if (iv > 255) iv = 255;
        lut_[i] = static_cast<uint8_t>(iv);
    }
}

void GammaNode::SetGamma(double g) {
    if (g <= 0.0) { ISP_LOG_WARN << "Gamma <= 0 ignored"; return; }
    gamma_.store(g);
    rebuild_lut(g);
    set_param_source(ParamSource::ManualOverride);
}

NodeResult GammaNode::process(const cv::Mat& in, cv::Mat& out,
                              const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_8U) {
        res.message = "Gamma expects 8-bit input (from N7 ToneMapping)";
        return res;
    }

    // Snapshot LUT (256 bytes, cheap to copy under lock).
    std::array<uint8_t, 256> lut;
    {
        std::lock_guard<std::mutex> lk(lut_mutex_);
        lut = lut_;
    }

    out.create(in.size(), in.type());
    const int H = in.rows, W = in.cols, C = in.channels();

    // Apply LUT to every channel (sRGB gamma is per-channel identical).
    #pragma omp parallel for
    for (int y = 0; y < H; ++y) {
        const uint8_t* ri = in.ptr<uint8_t>(y);
        uint8_t* ro = out.ptr<uint8_t>(y);
        const int n = W * C;
        for (int i = 0; i < n; ++i) {
            ro[i] = lut[ri[i]];
        }
    }

    res.ok = true;
    res.message = "Gamma applied";

    auto t1 = std::chrono::steady_clock::now();
    res.elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    cv::meanStdDev(out, res.mean, res.stddev);
    double mn, mx; cv::minMaxLoc(out, &mn, &mx);
    res.min_val = mn; res.max_val = mx;

    dump_intermediate(out, ctx, "out");
    return res;
}

} // namespace isp
