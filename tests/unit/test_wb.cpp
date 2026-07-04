// test_wb.cpp - N5 White Balance 单元测试
// 验证增益 1,1,1 输出==输入; 增益 2,1,1 通道翻倍钳位
// 文档 32.1: 16-bit 线性运算 AbsDiff == 0
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/white_balance_node.h"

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

// 构造 CV_16UC3 图 (OpenCV BGR 顺序)
cv::Mat make_bgr16(int H, int W, uint16_t b, uint16_t g, uint16_t r) {
    return cv::Mat(H, W, CV_16UC3, cv::Scalar(b, g, r));
}

int count_diff(const cv::Mat& a, const cv::Mat& b) {
    cv::Mat diff;
    cv::absdiff(a, b, diff);
    return cv::countNonZero(diff.reshape(1));
}
} // namespace

// 增益 1,1,1: 输出==输入。AbsDiff==0
TEST(WBNodeTest, UnityGainsNoChange) {
    isp::WhiteBalanceNode wb;
    wb.SetGains(1.0, 1.0, 1.0);
    auto ctx = make_ctx(12);

    cv::Mat in = make_bgr16(4, 4, 1000, 2000, 3000);
    cv::Mat out;
    auto res = wb.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(count_diff(out, in), 0);
}

// 增益 2,1,1: 第一个通道(c=0)翻倍, 其余不变
// 注: 代码中 SetGains(r,g,b) -> gains[0]=r 应用到通道 c=0 (BGR 中的 B)
TEST(WBNodeTest, GainFirstChannelDouble) {
    isp::WhiteBalanceNode wb;
    wb.SetGains(2.0, 1.0, 1.0);
    auto ctx = make_ctx(12);

    // BGR 输入: B=1000, G=2000, R=3000
    cv::Mat in = make_bgr16(4, 4, 1000, 2000, 3000);
    cv::Mat out;
    auto res = wb.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    // 期望 BGR: B=2000(翻倍), G=2000, R=3000
    cv::Vec3w v = out.at<cv::Vec3w>(0, 0);
    EXPECT_EQ(v[0], 2000); // B * 2
    EXPECT_EQ(v[1], 2000); // G * 1
    EXPECT_EQ(v[2], 3000); // R * 1
}

// 增益翻倍后钳位: 输入超过 max_dn/2 的通道翻倍后钳到 max_dn
TEST(WBNodeTest, GainClampToMaxDN) {
    isp::WhiteBalanceNode wb;
    wb.SetGains(2.0, 1.0, 1.0);
    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn(); // 4095

    // B=3000 * 2 = 6000 -> 钳到 4095
    cv::Mat in = make_bgr16(4, 4, 3000, 1000, 1000);
    cv::Mat out;
    auto res = wb.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    cv::Vec3w v = out.at<cv::Vec3w>(0, 0);
    EXPECT_EQ(v[0], static_cast<uint16_t>(max_dn)); // 钳位
    EXPECT_EQ(v[1], 1000);
    EXPECT_EQ(v[2], 1000);
}
