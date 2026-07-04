// test_tone_mapping.cpp - N7 Tone Mapping 单元测试
// 验证 16->8 bit 映射范围、THRESH_TRUNC 截断、输出类型 CV_8UC3
// 文档 19.1: THRESH_TRUNC 防止 ADC 溢出破坏映射
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/tone_mapping_node.h"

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

cv::Mat make_bgr16(int H, int W, uint16_t b, uint16_t g, uint16_t r) {
    return cv::Mat(H, W, CV_16UC3, cv::Scalar(b, g, r));
}
} // namespace

// convertScaleAbs: 16U 输入, max_dn=4095, 输出 8U 范围 [0,255]
TEST(ToneMappingNodeTest, LinearScaleTo8Bit) {
    isp::ToneMappingNode tm;
    tm.SetInputRange(4095.0);
    auto ctx = make_ctx(12);

    // 输入全 max_dn -> 输出全 255
    cv::Mat in = make_bgr16(4, 4, 4095, 4095, 4095);
    cv::Mat out;
    auto res = tm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(out.type(), CV_8UC3);
    double mn, mx;
    cv::minMaxLoc(out.reshape(1), &mn, &mx);
    EXPECT_GE(mn, 0.0);
    EXPECT_LE(mx, 255.0);
    EXPECT_EQ(mx, 255.0);

    // 输入全 0 -> 输出全 0
    cv::Mat in0 = make_bgr16(4, 4, 0, 0, 0);
    cv::Mat out0;
    ASSERT_TRUE(tm.process(in0, out0, ctx).ok);
    cv::minMaxLoc(out0.reshape(1), &mn, &mx);
    EXPECT_EQ(mn, 0.0);
    EXPECT_EQ(mx, 0.0);
}

// THRESH_TRUNC: 输入有 > max_dn 的值 -> 截到 max_dn 后映射
TEST(ToneMappingNodeTest, ThreshTruncClamp) {
    isp::ToneMappingNode tm;
    tm.SetInputRange(4095.0);
    auto ctx = make_ctx(12);

    // 输入 5000 > 4095, 应截到 4095 后映射到 255
    cv::Mat in = make_bgr16(4, 4, 5000, 5000, 5000);
    cv::Mat out;
    auto res = tm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(out.type(), CV_8UC3);
    cv::Vec3b v = out.at<cv::Vec3b>(0, 0);
    EXPECT_EQ(v[0], 255); // 截断后映射到 255
    EXPECT_EQ(v[1], 255);
    EXPECT_EQ(v[2], 255);
}

// 输出类型 CV_8UC3
TEST(ToneMappingNodeTest, OutputTypeCV8UC3) {
    isp::ToneMappingNode tm;
    tm.SetInputRange(4095.0);
    auto ctx = make_ctx(12);

    cv::Mat in = make_bgr16(4, 4, 2048, 2048, 2048);
    cv::Mat out;
    auto res = tm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(out.type(), CV_8UC3);
    EXPECT_EQ(out.channels(), 3);
    EXPECT_EQ(out.rows, 4);
    EXPECT_EQ(out.cols, 4);
}
