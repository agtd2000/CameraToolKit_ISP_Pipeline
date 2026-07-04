// test_dpc.cpp - N1 Dead Pixel Correction 单元测试
// 验证坏点检测+中值替换、修复后无异常像素、边界不崩
// 文档 32.1: 16-bit 线性运算 AbsDiff == 0 (修复后与邻域一致)
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/dpc_node.h"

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

cv::Mat make_raw(int H, int W, uint16_t fill_val, int /*bits*/) {
    return cv::Mat(H, W, CV_16U, cv::Scalar(fill_val));
}
} // namespace

// 坏点检测+中值替换: 构造明显坏点(=Max_DN), 邻域=1000, SetDarkNoise(10)
// 阈值 = k * dn = 6 * 10 = 60; 坏点 diff = 4095-1000 = 3095 > 60 -> 替换为中值(1000)
TEST(DPCNodeTest, DetectAndRepairBadPixel) {
    isp::DPCNode dpc;
    dpc.SetDarkNoise(10.0); // th = 6.0 * 10 = 60
    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn(); // 4095

    // 8x8 全 1000, 中间 (4,4) 设为 Max_DN (坏点)
    cv::Mat in = make_raw(8, 8, 1000, 12);
    in.at<uint16_t>(4, 4) = static_cast<uint16_t>(max_dn);

    cv::Mat out;
    auto res = dpc.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    // 坏点应被同相位中值(1000)替换
    EXPECT_EQ(out.at<uint16_t>(4, 4), 1000);

    // 修复后无异常像素: 最大值不应超过正常范围
    double mn, mx;
    cv::minMaxLoc(out, &mn, &mx);
    EXPECT_LE(mx, 1000.0); // 所有像素 <= 1000
}

// 边界: 全 0 输入不崩
TEST(DPCNodeTest, BoundaryAllZero) {
    isp::DPCNode dpc;
    dpc.SetDarkNoise(10.0);
    auto ctx = make_ctx(12);

    cv::Mat in = make_raw(8, 8, 0, 12);
    cv::Mat out;
    auto res = dpc.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    double mn, mx;
    cv::minMaxLoc(out, &mn, &mx);
    EXPECT_EQ(mn, 0.0);
    EXPECT_EQ(mx, 0.0);
}

// 边界: 全 Max_DN 输入不崩
TEST(DPCNodeTest, BoundaryAllMaxDN) {
    isp::DPCNode dpc;
    dpc.SetDarkNoise(10.0);
    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn();

    cv::Mat in = make_raw(8, 8, static_cast<uint16_t>(max_dn), 12);
    cv::Mat out;
    auto res = dpc.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    double mn, mx;
    cv::minMaxLoc(out, &mn, &mx);
    EXPECT_EQ(mx, static_cast<double>(max_dn)); // 邻域中值 = max_dn, 无修改
}
