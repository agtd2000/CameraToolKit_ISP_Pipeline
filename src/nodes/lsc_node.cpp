// lsc_node.cpp - N2 Lens Shading Correction + PRNU (docs 18.2).
#include "nodes/lsc_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>
#include <cmath>

namespace isp {

// Rebuild the cached combined gain map (caller holds pm_).
static void rebuild_combined_unlocked(cv::Mat& combined,
                                      const cv::Mat& gain,
                                      const cv::Mat& prnu) {
    if (!gain.empty() && !prnu.empty()) {
        cv::multiply(gain, prnu, combined, 1.0, CV_32F);
    } else if (!gain.empty()) {
        combined = gain.clone();
    } else if (!prnu.empty()) {
        combined = prnu.clone();
    } else {
        combined.release();
    }
}

void LSCNode::SetGainMap(const cv::Mat& gain_map) {
    std::lock_guard<std::mutex> lk(pm_);
    if (gain_map.empty()) {
        gain_map_.release();
    } else {
        if (gain_map.type() != CV_32F) gain_map.convertTo(gain_map_, CV_32F);
        else                           gain_map_ = gain_map.clone();
    }
    rebuild_combined_unlocked(combined_, gain_map_, prnu_map_);
    has_gain_.store(!combined_.empty());
}

void LSCNode::SetPRNUMap(const cv::Mat& prnu_map) {
    std::lock_guard<std::mutex> lk(pm_);
    if (prnu_map.empty()) {
        prnu_map_.release();
    } else {
        if (prnu_map.type() != CV_32F) prnu_map.convertTo(prnu_map_, CV_32F);
        else                           prnu_map_ = prnu_map.clone();
    }
    rebuild_combined_unlocked(combined_, gain_map_, prnu_map_);
    has_gain_.store(!combined_.empty());
}

bool LSCNode::data_ready() const {
    return has_gain_.load();
}

NodeResult LSCNode::process(const cv::Mat& in, cv::Mat& out,
                            const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U) {
        res.message = "LSC expects CV_16U raw input";
        return res;
    }

    // Snapshot the cached combined gain map under lock (hot-update safe).
    cv::Mat combined;
    {
        std::lock_guard<std::mutex> lk(pm_);
        combined = combined_;        // shallow copy, refcounted
    }
    if (combined.empty()) {
        res.message = "LSC: gain map not set";
        return res;
    }

    const int max_dn = ctx.bit_depth.max_dn();

    // Resize combined to match input if shapes differ.
    cv::Mat gain;
    if (combined.size() == in.size()) {
        gain = combined;
    } else {
        cv::resize(combined, gain, in.size(), 0, 0, cv::INTER_LINEAR);
    }

    // Per-pixel gain (no neighborhood dependency) -> in-place is safe.
    out = prepare_output(in, CV_16U, ctx, /*inplace=*/true);

    const int H = in.rows, W = in.cols;
    #pragma omp parallel for
    for (int y = 0; y < H; ++y) {
        const uint16_t* ri = in.ptr<uint16_t>(y);
        uint16_t* ro = out.ptr<uint16_t>(y);
        const float* rg = gain.ptr<float>(y);
        for (int x = 0; x < W; ++x) {
            double v = static_cast<double>(ri[x]) * static_cast<double>(rg[x]);
            int iv = static_cast<int>(std::round(v));
            if (iv < 0) iv = 0;
            if (iv > max_dn) iv = max_dn;
            ro[x] = static_cast<uint16_t>(iv);
        }
    }

    res.ok = true;
    res.message = "LSC: gain + PRNU applied";

    auto t1 = std::chrono::steady_clock::now();
    res.elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // Stats
    cv::meanStdDev(out, res.mean, res.stddev);
    double mn, mx; cv::minMaxLoc(out, &mn, &mx);
    res.min_val = mn; res.max_val = mx;

    dump_intermediate(out, ctx, "out");
    ISP_LOG_DEBUG << res.message << " in " << res.elapsed_ms << "ms";
    return res;
}

} // namespace isp
