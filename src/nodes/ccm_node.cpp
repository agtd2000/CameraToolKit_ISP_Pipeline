// ccm_node.cpp - N6 Color Correction Matrix (docs 5.3, 15.1).
#include "nodes/ccm_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>

namespace isp {

void CCMNode::SetMatrix(const cv::Matx33d& m) {
    std::lock_guard<std::mutex> lk(pm_);
    matrix_ = m;
    has_matrix_ = true;
}

void CCMNode::SetOffset(const cv::Vec3d& o) {
    std::lock_guard<std::mutex> lk(pm_);
    offset_ = o;
}

bool CCMNode::ValidateMatrix(std::string& reason) const {
    std::lock_guard<std::mutex> lk(pm_);
    cv::Matx33d m = matrix_;

    // 每行和应接近 1.0 (容差 0.05), 保证灰度守恒 (docs 15.1)
    for (int r = 0; r < 3; ++r) {
        double sum = m(r, 0) + m(r, 1) + m(r, 2);
        if (std::abs(sum - 1.0) > 0.05) {
            reason = "row " + std::to_string(r) +
                     " sum=" + std::to_string(sum) +
                     " deviates from 1.0 (tol 0.05)";
            return false;
        }
    }

    // 行列式接近 0 视为退化矩阵
    const double det = cv::determinant(m);
    if (std::abs(det) < 1e-6) {
        reason = "matrix near-singular, det=" + std::to_string(det);
        return false;
    }

    return true;
}

bool CCMNode::data_ready() const {
    std::lock_guard<std::mutex> lk(pm_);
    return has_matrix_;
}

NodeResult CCMNode::process(const cv::Mat& in, cv::Mat& out,
                            const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U || in.channels() != 3) {
        res.message = "CCM expects CV_16UC3 input";
        return res;
    }

    // 参数热更新快照
    cv::Matx33d M;
    cv::Vec3d off;
    {
        std::lock_guard<std::mutex> lk(pm_);
        M = matrix_;
        off = offset_;
    }
    const int max_dn = ctx.bit_depth.max_dn();

    // 矩阵运算读多通道写多通道, 用新缓冲避免 in-place 风险
    out = prepare_output(in, CV_16UC3, ctx, /*inplace=*/false);

    // 展开矩阵元素, 便于 OpenMP 内层高效访问
    const double m00 = M(0, 0), m01 = M(0, 1), m02 = M(0, 2);
    const double m10 = M(1, 0), m11 = M(1, 1), m12 = M(1, 2);
    const double m20 = M(2, 0), m21 = M(2, 1), m22 = M(2, 2);
    const double o0 = off[0], o1 = off[1], o2 = off[2];

    const int H = in.rows, W = in.cols;
    #pragma omp parallel for
    for (int y = 0; y < H; ++y) {
        const uint16_t* ri = in.ptr<uint16_t>(y);
        uint16_t* ro = out.ptr<uint16_t>(y);
        for (int x = 0; x < W; ++x) {
            const int idx = x * 3;
            const double r = ri[idx];
            const double g = ri[idx + 1];
            const double b = ri[idx + 2];
            // out = M * in + offset
            double vr_d = m00 * r + m01 * g + m02 * b + o0;
            double vg_d = m10 * r + m11 * g + m12 * b + o1;
            double vb_d = m20 * r + m21 * g + m22 * b + o2;
            // saturate_cast<uint16_t> 钳到 [0,65535], 再手动 max_dn 上限钳位
            uint16_t vr = cv::saturate_cast<uint16_t>(vr_d);
            uint16_t vg = cv::saturate_cast<uint16_t>(vg_d);
            uint16_t vb = cv::saturate_cast<uint16_t>(vb_d);
            if (vr > max_dn) vr = static_cast<uint16_t>(max_dn);
            if (vg > max_dn) vg = static_cast<uint16_t>(max_dn);
            if (vb > max_dn) vb = static_cast<uint16_t>(max_dn);
            ro[idx]     = vr;
            ro[idx + 1] = vg;
            ro[idx + 2] = vb;
        }
    }

    res.ok = true;
    res.message = "CCM: matrix + offset applied";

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
