// ob_node.cpp - N0 Optical Black subtraction (docs 18.1).
#include "nodes/ob_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>

namespace isp {

void OBNode::SetBlackLevel(double dn) {
    std::lock_guard<std::mutex> lk(pm_);
    black_level_dn_ = dn;
    data_loaded_.store(true);
}

void OBNode::SetDarkCurrentCompensation(double e_per_sec, double dn_per_e) {
    std::lock_guard<std::mutex> lk(pm_);
    dark_current_e_per_sec_ = e_per_sec;
    system_gain_dn_per_e_ = dn_per_e;
    data_loaded_.store(true);
}

void OBNode::SetDarkMap(const cv::Mat& dark_map_2d) {
    std::lock_guard<std::mutex> lk(pm_);
    if (!dark_map_2d.empty()) dark_map_2d_.convertTo(dark_map_2d_, CV_16S);
    else dark_map_2d_.release();
    data_loaded_.store(true);
}

double OBNode::GetBlackLevel() const {
    std::lock_guard<std::mutex> lk(pm_);
    return black_level_dn_;
}

bool OBNode::data_ready() const {
    return data_loaded_.load();
}

NodeResult OBNode::process(const cv::Mat& in, cv::Mat& out,
                           const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U) {
        res.message = "OB expects CV_16U raw input";
        return res;
    }

    // Snapshot params under lock (hot-update safe).
    double bl, dc, sg;
    bool use_map;
    cv::Mat map;
    {
        std::lock_guard<std::mutex> lk(pm_);
        bl = black_level_dn_;
        dc = dark_current_e_per_sec_;
        sg = system_gain_dn_per_e_;
        map = dark_map_2d_;            // shallow copy, refcounted
        use_map = !map.empty();
    }

    // Dark current contribution for the current exposure (DN).
    const double exposure_s = ctx.exposure_us * 1e-6;
    const double dc_dn = dc * exposure_s * sg;   // e-/s * s * DN/e = DN
    const double total_scalar = bl + dc_dn;
    const int max_dn = ctx.bit_depth.max_dn();

    // In-place is safe: subtraction is elementwise, no neighbor access.
    out = prepare_output(in, CV_16U, ctx, /*inplace=*/true);

    const int H = in.rows, W = in.cols;

    if (use_map && map.size() == in.size()) {
        #pragma omp parallel for
        for (int y = 0; y < H; ++y) {
            const uint16_t* ri = in.ptr<uint16_t>(y);
            uint16_t* ro = out.ptr<uint16_t>(y);
            const int16_t* rm = map.ptr<int16_t>(y);
            for (int x = 0; x < W; ++x) {
                // Subtract 2D DSNU map + scalar dark current. Lower clamp 0.
                int v = static_cast<int>(ri[x]) - static_cast<int>(rm[x])
                        - static_cast<int>(std::round(dc_dn));
                if (v < 0) v = 0;
                if (v > max_dn) v = max_dn;
                ro[x] = static_cast<uint16_t>(v);
            }
        }
    } else {
        // Scalar-only subtraction.
        const int sub = static_cast<int>(std::round(total_scalar));
        #pragma omp parallel for
        for (int y = 0; y < H; ++y) {
            const uint16_t* ri = in.ptr<uint16_t>(y);
            uint16_t* ro = out.ptr<uint16_t>(y);
            for (int x = 0; x < W; ++x) {
                int v = static_cast<int>(ri[x]) - sub;
                if (v < 0) v = 0;
                if (v > max_dn) v = max_dn;
                ro[x] = static_cast<uint16_t>(v);
            }
        }
    }

    res.ok = true;
    res.message = use_map ? "OB: 2D dark map + dark current" : "OB: scalar subtract";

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
