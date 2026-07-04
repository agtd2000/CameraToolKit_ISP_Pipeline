// denoise_node.cpp - N3 Raw-space denoise (docs N3).
#include "nodes/denoise_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>

namespace isp {

void DenoiseNode::SetStrength(double s) {
    std::lock_guard<std::mutex> lk(pm_);
    strength_ = (s < 0.0) ? 0.0 : (s > 1.0 ? 1.0 : s);
}

void DenoiseNode::SetDarkNoise(double dn) {
    std::lock_guard<std::mutex> lk(pm_);
    dark_noise_dn_ = dn;
}

NodeResult DenoiseNode::process(const cv::Mat& in, cv::Mat& out,
                                const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U) {
        res.message = "Denoise expects CV_16U raw input";
        return res;
    }

    // Snapshot params under lock (hot-update safe).
    double strength;
    double dark_noise;
    {
        std::lock_guard<std::mutex> lk(pm_);
        strength = strength_;
        dark_noise = dark_noise_dn_;
    }

    const int max_dn = ctx.bit_depth.max_dn();

    // Adaptive strength: when dark_noise is known (from SCM), auto-scale
    // the filter kernel. Strength stays in [0,1] but the effective ksize
    // grows with the noise level so that high-noise sensors get stronger
    // smoothing. The user-set strength is treated as the upper bound.
    //
    // Mapping (bit-depth agnostic, relative to Max_DN):
    //   dark_noise / Max_DN < 0.5%  -> strength * 0.6  (clean sensor)
    //   dark_noise / Max_DN < 1.5%  -> strength * 0.8
    //   dark_noise / Max_DN < 3.0%  -> strength * 1.0
    //   dark_noise / Max_DN >= 3.0% -> strength * 1.2 (noisy sensor)
    if (dark_noise > 0.0 && max_dn > 0) {
        double ratio = dark_noise / static_cast<double>(max_dn);
        double scale = 1.0;
        if      (ratio < 0.005) scale = 0.6;
        else if (ratio < 0.015) scale = 0.8;
        else if (ratio < 0.030) scale = 1.0;
        else                    scale = 1.2;
        strength = std::min(1.0, strength * scale);
    }

    const int H = in.rows, W = in.cols;

    // Filtering reads neighborhoods -> cannot be in-place.
    out = prepare_output(in, CV_16U, ctx, /*inplace=*/false);
    in.copyTo(out);

    if (strength <= 0.0) {
        res.ok = true;
        res.message = "Denoise: bypass (strength=0)";
    } else {
        // ksize = 2*int(strength*3)+1 -> {3,5,7} for strength in (0,1].
        int k = static_cast<int>(strength * 3.0);
        if (k < 1) k = 1;
        if (k > 3) k = 3;
        const int ksize = 2 * k + 1;

        // Split into 4 Bayer-phase sub-images (y%2,x%2), filter each, merge.
        // medianBlur supports CV_16U for ksize 3/5/7, so we keep the native
        // 16U depth (no float round-trip) for efficiency and robustness.
        const int phases[4][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};

        #pragma omp parallel for
        for (int pi = 0; pi < 4; ++pi) {
            const int py = phases[pi][0];
            const int px = phases[pi][1];
            // Valid sub-image dims for this phase (handles odd H/W).
            const int vh = (py < H) ? (H - py + 1) / 2 : 0;
            const int vw = (px < W) ? (W - px + 1) / 2 : 0;
            if (vh < 1 || vw < 1) continue;

            // Gather same-phase pixels into a contiguous sub-image.
            cv::Mat sub(vh, vw, CV_16U);
            for (int yy = 0; yy < vh; ++yy) {
                const uint16_t* src = in.ptr<uint16_t>(2 * yy + py);
                uint16_t* dst = sub.ptr<uint16_t>(yy);
                for (int xx = 0; xx < vw; ++xx) {
                    dst[xx] = src[2 * xx + px];
                }
            }

            // Edge-preserving median filter on the isolated phase.
            cv::Mat filt;
            cv::medianBlur(sub, filt, ksize);

            // Scatter filtered values back to their original positions.
            // Phases are disjoint -> parallel writes to `out` are race-free.
            for (int yy = 0; yy < vh; ++yy) {
                uint16_t* dst = out.ptr<uint16_t>(2 * yy + py);
                const uint16_t* src = filt.ptr<uint16_t>(yy);
                for (int xx = 0; xx < vw; ++xx) {
                    uint16_t v = src[xx];
                    if (v > max_dn) v = static_cast<uint16_t>(max_dn);
                    dst[2 * xx + px] = v;
                }
            }
        }

        res.ok = true;
        res.message = "Denoise: medianBlur per Bayer phase";
    }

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
