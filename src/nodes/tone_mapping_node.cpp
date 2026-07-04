// tone_mapping_node.cpp - N7 Tone Mapping (docs 5.2, 19.1).
#include "nodes/tone_mapping_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>

namespace isp {

void ToneMappingNode::SetInputRange(double max_dn) {
    std::lock_guard<std::mutex> lk(pm_);
    max_dn_ = max_dn;
    has_range_ = true;
}

double ToneMappingNode::input_range() const {
    std::lock_guard<std::mutex> lk(pm_);
    return max_dn_;
}

bool ToneMappingNode::data_ready() const {
    std::lock_guard<std::mutex> lk(pm_);
    return has_range_;
}

NodeResult ToneMappingNode::process(const cv::Mat& in, cv::Mat& out,
                                    const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U || in.channels() != 3) {
        res.message = "ToneMapping expects CV_16UC3 input";
        return res;
    }

    // 参数快照; 未设置则 fallback 到当前位深满量程
    double range;
    bool has_range;
    {
        std::lock_guard<std::mutex> lk(pm_);
        range = max_dn_;
        has_range = has_range_;
    }
    if (!has_range || range <= 0.0) {
        range = static_cast<double>(ctx.bit_depth.max_dn());
    }
    if (range <= 0.0) {
        res.message = "ToneMapping: invalid input range";
        return res;
    }

    // 预检查: 把超过 max_dn 的值截到 max_dn, 防止 ADC 溢出破坏映射
    cv::Mat truncated;
    cv::threshold(in, truncated, range, range, cv::THRESH_TRUNC);

    // 线性映射到 8-bit: out_8 = round(in * 255 / max_dn)
    // convertScaleAbs 内部 = saturate_cast<uchar>(|src*alpha+beta|), 自动取整与饱和
    // 类型从 16U 变 8U, 不可 in-place
    out = prepare_output(in, CV_8UC3, ctx, /*inplace=*/false);
    const double alpha = 255.0 / range;
    cv::convertScaleAbs(truncated, out, alpha, 0.0);

    res.ok = true;
    res.message = "ToneMapping: 16->8 bit linear scale";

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
