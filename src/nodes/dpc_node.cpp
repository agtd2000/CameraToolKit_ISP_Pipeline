// dpc_node.cpp - N1 Dead Pixel Correction (docs 18.1 / N1).
#include "nodes/dpc_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <chrono>
#include <vector>

namespace isp {

void DPCNode::SetDarkNoise(double dn) {
    std::lock_guard<std::mutex> lk(pm_);
    dark_noise_dn_ = dn;
    has_noise_.store(dn > 0.0);
}

void DPCNode::SetThresholdK(double k) {
    std::lock_guard<std::mutex> lk(pm_);
    threshold_k_ = k;
}

void DPCNode::SetBadPixelMap(const std::vector<cv::Point>& pts) {
    std::lock_guard<std::mutex> lk(pm_);
    static_bad_ = pts;
    has_static_.store(!pts.empty());
}

bool DPCNode::data_ready() const {
    return has_noise_.load() || has_static_.load();
}

NodeResult DPCNode::process(const cv::Mat& in, cv::Mat& out,
                            const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U) {
        res.message = "DPC expects CV_16U raw input";
        return res;
    }

    // Snapshot params under lock (hot-update safe).
    double dn, k;
    std::vector<cv::Point> bad;
    {
        std::lock_guard<std::mutex> lk(pm_);
        dn = dark_noise_dn_;
        k = threshold_k_;
        bad = static_bad_;            // copy
    }

    const int max_dn = ctx.bit_depth.max_dn();
    // Dynamic threshold: k * dark_noise_dn (bit-depth agnostic, dn from SCM).
    const double th = k * dn;

    // DPC has neighborhood dependency -> use a separate output buffer,
    // read neighbors from the const `in`, write repairs to `out`.
    out = prepare_output(in, CV_16U, ctx, /*inplace=*/false);
    in.copyTo(out);   // start from a copy; only bad pixels get overwritten

    const int H = in.rows, W = in.cols;

    // Same-phase (Bayer) 8-neighborhood at 2x2 stride: every neighbor shares
    // the (y%2,x%2) phase, so no cross-color bleed. Stride 2 requires a 2-px
    // border margin (no OOB).
    const int dy8[8] = {-2, -2, -2,  0, 0,  2, 2, 2};
    const int dx8[8] = {-2,  0,  2, -2, 2, -2, 0, 2};

    // Dynamic detection + repair (skip 2-px border for stride-2 safety).
    if (dn > 0.0) {
        #pragma omp parallel for
        for (int y = 2; y < H - 2; ++y) {
            const uint16_t* ri = in.ptr<uint16_t>(y);
            uint16_t* ro = out.ptr<uint16_t>(y);
            for (int x = 2; x < W - 2; ++x) {
                const int v = ri[x];
                uint16_t nbrs[8];
                for (int i = 0; i < 8; ++i) {
                    nbrs[i] = in.ptr<uint16_t>(y + dy8[i])[x + dx8[i]];
                }
                // Median of 8 (even count): take the 4th element (index 3).
                std::nth_element(nbrs, nbrs + 3, nbrs + 8);
                const int med = nbrs[3];
                int diff = v - med;
                if (diff < 0) diff = -diff;
                if (diff > th) {
                    // Bad pixel: replace with same-phase median, clamp to range.
                    int r = med;
                    if (r < 0) r = 0;
                    if (r > max_dn) r = max_dn;
                    ro[x] = static_cast<uint16_t>(r);
                }
            }
        }
    }

    // Static bad pixel list: force-replace with same-phase median.
    // Reading from `in` (const, never written) keeps the parallel pass race-free.
    const int n_bad = static_cast<int>(bad.size());
    if (n_bad > 0) {
        #pragma omp parallel for
        for (int idx = 0; idx < n_bad; ++idx) {
            const cv::Point& p = bad[idx];
            const int y = p.y, x = p.x;
            if (y < 2 || y >= H - 2 || x < 2 || x >= W - 2) continue;
            uint16_t nbrs[8];
            for (int i = 0; i < 8; ++i) {
                nbrs[i] = in.ptr<uint16_t>(y + dy8[i])[x + dx8[i]];
            }
            std::nth_element(nbrs, nbrs + 3, nbrs + 8);
            int r = nbrs[3];
            if (r < 0) r = 0;
            if (r > max_dn) r = max_dn;
            out.ptr<uint16_t>(y)[x] = static_cast<uint16_t>(r);
        }
    }

    if (dn > 0.0 && !bad.empty())      res.message = "DPC: dynamic + static";
    else if (dn > 0.0)                 res.message = "DPC: dynamic threshold";
    else if (!bad.empty())             res.message = "DPC: static map only";
    else                               res.message = "DPC: no-op";
    res.ok = true;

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
