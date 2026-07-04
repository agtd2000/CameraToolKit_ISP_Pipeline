// demosaic_node.cpp - N4 Demosaicing (Bayer -> RGB) + chroma denoise (docs 23).
#include "nodes/demosaic_node.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>

namespace isp {

// 传感器 Bayer 模式 -> OpenCV cvtColor 码。
// 注意：OpenCV 的 Bayer 命名约定与传感器约定存在 1 像素偏移，
// 故传感器 RGGB 对应 COLOR_BayerBG2BGR，其余类推。
static int bayer_to_cv_code(BayerPattern p) {
    switch (p) {
        case BayerPattern::RGGB: return cv::COLOR_BayerBG2BGR;
        case BayerPattern::BGGR: return cv::COLOR_BayerRG2BGR;
        case BayerPattern::GBRG: return cv::COLOR_BayerGR2BGR;
        case BayerPattern::GRBG: return cv::COLOR_BayerGB2BGR;
    }
    return cv::COLOR_BayerBG2BGR;
}

void DemosaicNode::SetBayerPattern(BayerPattern p) {
    pattern_.store(static_cast<int>(p));
}

void DemosaicNode::SetAlgorithm(DemosaicAlgo a) {
    algo_.store(static_cast<int>(a));
}

void DemosaicNode::EnableFCS(bool on) {
    fcs_on_.store(on);
}

NodeResult DemosaicNode::process(const cv::Mat& in, cv::Mat& out,
                                 const NodeContext& ctx) {
    NodeResult res;
    auto t0 = std::chrono::steady_clock::now();

    if (in.empty()) { res.message = "empty input"; return res; }
    if (in.depth() != CV_16U || in.channels() != 1) {
        res.message = "Demosaic expects CV_16U single-channel Bayer input";
        return res;
    }

    // 热更新快照（原子量读取）.
    const BayerPattern pat = static_cast<BayerPattern>(pattern_.load());
    const DemosaicAlgo algo = static_cast<DemosaicAlgo>(algo_.load());
    const bool fcs_on = fcs_on_.load();
    const int max_dn = ctx.bit_depth.max_dn();
    const int cv_code = bayer_to_cv_code(pat);

    // 复用成员缓冲 work_rgb_，避免每帧 new.
    if (work_rgb_.size() != in.size() || work_rgb_.type() != CV_16UC3) {
        work_rgb_.create(in.size(), CV_16UC3);
    }

    // ---- Step 1: 双线性 demosaic（所有算法的基线）----
    cv::cvtColor(in, work_rgb_, cv_code);

    // ---- Step 2: 算法分支 ----
    if (algo == DemosaicAlgo::EdgeAware) {
        // 简化版边缘感知：Freeman 中值色差法。
        // 1) 双线性得到 B/G/R；
        // 2) 计算色差 R-G、B-G（32F），各做 3x3 中值滤波，抑制拉链与伪彩；
        // 3) 重建 R = G + med(R-G)，B = G + med(B-G)，G 保持。
        cv::Mat ch[3];
        cv::split(work_rgb_, ch);                 // BGR 顺序: B,G,R
        cv::Mat Gf, Rf, Bf;
        ch[0].convertTo(Bf, CV_32F);
        ch[1].convertTo(Gf, CV_32F);
        ch[2].convertTo(Rf, CV_32F);
        cv::Mat Rg = Rf - Gf;
        cv::Mat Bg = Bf - Gf;
        #pragma omp parallel sections
        {
            #pragma omp section
            cv::medianBlur(Rg, Rg, 3);
            #pragma omp section
            cv::medianBlur(Bg, Bg, 3);
        }
        // 用滤波后的色差重建 RGB 并钳位.
        #pragma omp parallel for
        for (int y = 0; y < work_rgb_.rows; ++y) {
            cv::Vec3w* pr = work_rgb_.ptr<cv::Vec3w>(y);
            const float* pg = Gf.ptr<float>(y);
            const float* prg = Rg.ptr<float>(y);
            const float* pbg = Bg.ptr<float>(y);
            for (int x = 0; x < work_rgb_.cols; ++x) {
                int b = static_cast<int>(std::round(pg[x] + pbg[x]));
                int g = static_cast<int>(std::round(pg[x]));
                int r = static_cast<int>(std::round(pg[x] + prg[x]));
                if (b < 0) b = 0; else if (b > max_dn) b = max_dn;
                if (g < 0) g = 0; else if (g > max_dn) g = max_dn;
                if (r < 0) r = 0; else if (r > max_dn) r = max_dn;
                (*pr)[0] = static_cast<uint16_t>(b);
                (*pr)[1] = static_cast<uint16_t>(g);
                (*pr)[2] = static_cast<uint16_t>(r);
            }
        }
    } else if (algo == DemosaicAlgo::AHD) {
        // OpenCV 未直接暴露 AHD；保留接口，退化为双线性（已于 Step 1 完成）。
        // 如需更高质量，可在此扩展为 Malvar-He-Cutler 等高阶插值。
    }
    // Bilinear: 无额外处理.

    // ---- Step 3: 伪彩抑制 FCS (docs 23.2) ----
    if (fcs_on) {
        // 转 YCrCb，对 Cb/Cr 做 3x3 中值滤波去除伪彩，再转回 BGR。
        // cvtColor 的 YCrCb 仅对 8U/32F 完整支持，故先转 32F.
        cv::Mat f, ycrcb;
        work_rgb_.convertTo(f, CV_32F);
        cv::cvtColor(f, ycrcb, cv::COLOR_BGR2YCrCb);
        cv::Mat ch[3];
        cv::split(ycrcb, ch);                      // Y, Cr, Cb
        #pragma omp parallel sections
        {
            #pragma omp section
            cv::medianBlur(ch[1], ch[1], 3);       // Cr
            #pragma omp section
            cv::medianBlur(ch[2], ch[2], 3);       // Cb
        }
        cv::merge(ch, 3, ycrcb);
        cv::cvtColor(ycrcb, f, cv::COLOR_YCrCb2BGR);
        // 转回 16U 并钳位.
        #pragma omp parallel for
        for (int y = 0; y < f.rows; ++y) {
            const cv::Vec3f* pf = f.ptr<cv::Vec3f>(y);
            cv::Vec3w* pr = work_rgb_.ptr<cv::Vec3w>(y);
            for (int x = 0; x < f.cols; ++x) {
                for (int c = 0; c < 3; ++c) {
                    int v = static_cast<int>(std::round((*pf)[c]));
                    if (v < 0) v = 0; else if (v > max_dn) v = max_dn;
                    (*pr)[c] = static_cast<uint16_t>(v);
                }
            }
        }
    } else {
        // FCS 关闭：仅做最终钳位，确保落在 [0, max_dn].
        #pragma omp parallel for
        for (int y = 0; y < work_rgb_.rows; ++y) {
            cv::Vec3w* pr = work_rgb_.ptr<cv::Vec3w>(y);
            for (int x = 0; x < work_rgb_.cols; ++x) {
                for (int c = 0; c < 3; ++c) {
                    int v = static_cast<int>((*pr)[c]);
                    if (v > max_dn) v = max_dn;    // uint16 已 >=0
                    (*pr)[c] = static_cast<uint16_t>(v);
                }
            }
        }
    }

    // 输出：浅拷贝复用 work_rgb_ 缓冲（cv::Mat 引用计数）.
    out = work_rgb_;

    res.ok = true;
    res.message = "Demosaic: ";
    switch (algo) {
        case DemosaicAlgo::Bilinear:  res.message += "Bilinear"; break;
        case DemosaicAlgo::EdgeAware: res.message += "EdgeAware(freeman-median)"; break;
        case DemosaicAlgo::AHD:       res.message += "AHD(bilinear-fallback)"; break;
    }
    res.message += fcs_on ? " +FCS" : " noFCS";

    auto t1 = std::chrono::steady_clock::now();
    res.elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // 统计.
    cv::meanStdDev(out, res.mean, res.stddev);
    double mn, mx; cv::minMaxLoc(out, &mn, &mx);
    res.min_val = mn; res.max_val = mx;

    dump_intermediate(out, ctx, "out");
    ISP_LOG_DEBUG << res.message << " in " << res.elapsed_ms << "ms";
    return res;
}

} // namespace isp
