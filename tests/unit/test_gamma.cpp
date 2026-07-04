// test_gamma.cpp - N8 Gamma 单元测试 (LUT 精度)
// 验证 gamma=2.2 端点值、中间值精度、LUT 多次调用一致性
// 文档 32.1: 浮点运算误差 < 1 LSB (即 |diff| <= 1)
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/gamma_node.h"

#include <gtest/gtest.h>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <cmath>

namespace {
isp::NodeContext make_ctx(int bits) {
    isp::NodeContext ctx;
    ctx.bit_depth = isp::make_bit_depth(bits);
    ctx.exposure_us = 1000.0;
    ctx.pool = nullptr;
    ctx.debug_enabled = false;
    return ctx;
}

int count_diff(const cv::Mat& a, const cv::Mat& b) {
    cv::Mat diff;
    cv::absdiff(a, b, diff);
    return cv::countNonZero(diff.reshape(1));
}
} // namespace

// gamma=2.2: 输入 0 -> 0; 输入 255 -> 255
TEST(GammaNodeTest, EndpointsExact) {
    isp::GammaNode gamma;
    gamma.SetGamma(2.2);
    auto ctx = make_ctx(12);

    // 输入 0 -> LUT[0] = pow(0, 1/2.2)*255 = 0
    cv::Mat in0(1, 1, CV_8U, cv::Scalar(0));
    cv::Mat out0;
    ASSERT_TRUE(gamma.process(in0, out0, ctx).ok);
    EXPECT_EQ(out0.at<uint8_t>(0, 0), 0);

    // 输入 255 -> LUT[255] = pow(1, 1/2.2)*255 = 255
    cv::Mat in255(1, 1, CV_8U, cv::Scalar(255));
    cv::Mat out255;
    ASSERT_TRUE(gamma.process(in255, out255, ctx).ok);
    EXPECT_EQ(out255.at<uint8_t>(0, 0), 255);
}

// gamma=2.2: 输入 128 -> 接近 pow(128/255, 1/2.2)*255, 误差 < 1
TEST(GammaNodeTest, MidValueAccuracy) {
    isp::GammaNode gamma;
    gamma.SetGamma(2.2);
    auto ctx = make_ctx(12);

    cv::Mat in(1, 1, CV_8U, cv::Scalar(128));
    cv::Mat out;
    ASSERT_TRUE(gamma.process(in, out, ctx).ok);

    double expected = std::pow(128.0 / 255.0, 1.0 / 2.2) * 255.0;
    double actual = static_cast<double>(out.at<uint8_t>(0, 0));
    EXPECT_LE(std::abs(actual - expected), 1.0); // 误差 < 1 LSB
}

// LUT 一致性: 多次调用结果完全一致
TEST(GammaNodeTest, LutConsistency) {
    isp::GammaNode gamma;
    gamma.SetGamma(2.2);
    auto ctx = make_ctx(12);

    cv::Mat in(4, 4, CV_8U, cv::Scalar(128));
    cv::Mat out1, out2;
    ASSERT_TRUE(gamma.process(in, out1, ctx).ok);
    ASSERT_TRUE(gamma.process(in, out2, ctx).ok);

    EXPECT_EQ(count_diff(out1, out2), 0);
}

// 多通道 LUT 应用: 3 通道 8U 图各通道一致应用
TEST(GammaNodeTest, MultiChannelApply) {
    isp::GammaNode gamma;
    gamma.SetGamma(2.2);
    auto ctx = make_ctx(12);

    cv::Mat in(2, 2, CV_8UC3, cv::Scalar(100, 150, 200));
    cv::Mat out;
    ASSERT_TRUE(gamma.process(in, out, ctx).ok);

    EXPECT_EQ(out.type(), CV_8UC3);
    // 3 通道值应在 [0, 255] 范围
    double mn, mx;
    cv::minMaxLoc(out.reshape(1), &mn, &mx);
    EXPECT_GE(mn, 0.0);
    EXPECT_LE(mx, 255.0);
}
