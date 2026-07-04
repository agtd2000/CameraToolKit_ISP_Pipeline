// white_balance_node.cpp - N5 White Balance (docs 5.3).
#include "nodes/white_balance_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>

namespace isp {

void WhiteBalanceNode::SetGains(double r, double g, double b) {
    std::lock_guard<std::mutex> lk(pm_);
    gains_ = cv::Vec3f(static_cast<float>(r),
                       static_cast<float>(g),
                       static_cast<float>(b));
    has_gains_ = true;
}

void WhiteBalanceNode::SetGains(const cv::Vec3f& gains) {
    std::lock_guard<std::mutex> lk(pm_);
    gains_ = gains;
    has_gains_ = true;
}

cv::Vec3f WhiteBalanceNode::gains() const {
    std::lock_guard<std::mutex> lk(pm_);
    return gains_;
}

bool WhiteBalanceNode::data_ready() const {
    std::lock_guard<std::mutex> lk(pm_);
    return has_gains_;
}

NodeResult WhiteBalanceNode::process(const cv::Mat& in, cv::Mat& out,
                                     const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U || in.channels() != 3) {
        res.message = "WB expects CV_16UC3 input";
        return res;
    }

    // 参数热更新快照
    cv::Vec3f g;
    {
        std::lock_guard<std::mutex> lk(pm_);
        g = gains_;
    }
    const float gains[3] = { g[0], g[1], g[2] };
    const int max_dn = ctx.bit_depth.max_dn();

    // 逐通道增益: R*=r, G*=g, B*=b。逐像素无邻域依赖, in-place 可行。
    out = prepare_output(in, CV_16UC3, ctx, /*inplace=*/true);

    const int H = in.rows, W = in.cols;
    #pragma omp parallel for
    for (int y = 0; y < H; ++y) {
        const uint16_t* ri = in.ptr<uint16_t>(y);
        uint16_t* ro = out.ptr<uint16_t>(y);
        for (int x = 0; x < W; ++x) {
            const int idx = x * 3;
            for (int c = 0; c < 3; ++c) {
                // 增益后钳位 [0, max_dn]
                int v = static_cast<int>(std::round(ri[idx + c] * gains[c]));
                if (v < 0) v = 0;
                if (v > max_dn) v = max_dn;
                ro[idx + c] = static_cast<uint16_t>(v);
            }
        }
    }

    res.ok = true;
    res.message = "WB: per-channel gains applied";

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
