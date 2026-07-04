// test_demosaic.cpp - N4 Demosaic 单元测试
// 验证 Bayer 单通道 -> 3 通道输出、尺寸一致、不崩
// 文档 23.1: Edge-Aware 算法
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/demosaic_node.h"

#include <gtest/gtest.h>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

namespace {
isp::NodeContext make_ctx(int bits) {
    isp::NodeContext ctx;
    ctx.bit_depth = isp::make_bit_depth(bits);
    ctx.exposure_us = 1000.0;
    ctx.pool = nullptr;
    ctx.debug_enabled = false;
    return ctx;
}

// 构造有梯度的 Bayer 单通道图, 避免 demosaic 退化
cv::Mat make_bayer(int H, int W, int /*bits*/) {
    cv::Mat m(H, W, CV_16U);
    for (int y = 0; y < H; ++y) {
        uint16_t* p = m.ptr<uint16_t>(y);
        for (int x = 0; x < W; ++x) {
            p[x] = static_cast<uint16_t>(1000 + (x + y) * 50);
        }
    }
    return m;
}
} // namespace

// 输入 CV_16U 单通道 Bayer, 输出 CV_16UC3, channels==3, 尺寸一致
TEST(DemosaicNodeTest, OutputIs3ChannelSameSize) {
    isp::DemosaicNode dm;
    dm.SetBayerPattern(isp::BayerPattern::RGGB);
    dm.SetAlgorithm(isp::DemosaicAlgo::EdgeAware);
    auto ctx = make_ctx(12);

    cv::Mat in = make_bayer(8, 8, 12);
    cv::Mat out;
    auto res = dm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(out.type(), CV_16UC3);
    EXPECT_EQ(out.channels(), 3);
    EXPECT_EQ(out.rows, in.rows);
    EXPECT_EQ(out.cols, in.cols);
}

// 不崩: 输入全 0
TEST(DemosaicNodeTest, BoundaryAllZeroNoCrash) {
    isp::DemosaicNode dm;
    dm.SetBayerPattern(isp::BayerPattern::RGGB);
    dm.SetAlgorithm(isp::DemosaicAlgo::EdgeAware);
    auto ctx = make_ctx(12);

    cv::Mat in(8, 8, CV_16U, cv::Scalar(0));
    cv::Mat out;
    auto res = dm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(out.type(), CV_16UC3);
    double mn, mx;
    cv::minMaxLoc(out.reshape(1), &mn, &mx);
    EXPECT_EQ(mn, 0.0);
    EXPECT_EQ(mx, 0.0);
}

// 不崩: 输入全 Max_DN
TEST(DemosaicNodeTest, BoundaryAllMaxDNNoCrash) {
    isp::DemosaicNode dm;
    dm.SetBayerPattern(isp::BayerPattern::RGGB);
    dm.SetAlgorithm(isp::DemosaicAlgo::EdgeAware);
    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn();

    cv::Mat in(8, 8, CV_16U, cv::Scalar(max_dn));
    cv::Mat out;
    auto res = dm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(out.type(), CV_16UC3);
    // 输出值应在 [0, max_dn] 范围
    double mn, mx;
    cv::minMaxLoc(out.reshape(1), &mn, &mx);
    EXPECT_GE(mn, 0.0);
    EXPECT_LE(mx, static_cast<double>(max_dn));
}
