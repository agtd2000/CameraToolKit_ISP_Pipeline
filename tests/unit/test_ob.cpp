// test_ob.cpp - N0 Optical Black 单元测试
// 验证标量扣除、下限截断(不回绕)、暗电流补偿随曝光变化、边界用例
// 文档 32.1: 16-bit 线性运算 AbsDiff == 0
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/ob_node.h"

#include <gtest/gtest.h>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

namespace {
// 构造 NodeContext (bit_depth=make_bit_depth(bits), exposure_us=1000, pool=null)
isp::NodeContext make_ctx(int bits) {
    isp::NodeContext ctx;
    ctx.bit_depth = isp::make_bit_depth(bits);
    ctx.exposure_us = 1000.0;
    ctx.pool = nullptr;
    ctx.debug_enabled = false;
    return ctx;
}

// 构造 CV_16U 单通道 raw
cv::Mat make_raw(int H, int W, uint16_t fill_val, int /*bits*/) {
    return cv::Mat(H, W, CV_16U, cv::Scalar(fill_val));
}

// 计算两图 AbsDiff 非零像素数 (用于精确比较)
int count_diff(const cv::Mat& a, const cv::Mat& b) {
    cv::Mat diff;
    cv::absdiff(a, b, diff);
    return cv::countNonZero(diff.reshape(1));
}
} // namespace

// 标量扣除: black_level=100, 输入全 200 -> 输出全 100。AbsDiff==0
TEST(OBNodeTest, ScalarSubtractExact) {
    isp::OBNode ob;
    ob.SetBlackLevel(100.0);
    auto ctx = make_ctx(12);

    cv::Mat in = make_raw(4, 4, 200, 12);
    cv::Mat out;
    auto res = ob.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    cv::Mat expected(4, 4, CV_16U, cv::Scalar(100));
    EXPECT_EQ(count_diff(out, expected), 0);
}

// 下限截断: black_level=300, 输入全 200 -> 输出全 0 (不回绕成负数)
TEST(OBNodeTest, LowerClampNoWrap) {
    isp::OBNode ob;
    ob.SetBlackLevel(300.0);
    auto ctx = make_ctx(12);

    cv::Mat in = make_raw(4, 4, 200, 12);
    cv::Mat out;
    auto res = ob.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    cv::Mat expected(4, 4, CV_16U, cv::Scalar(0));
    EXPECT_EQ(count_diff(out, expected), 0);

    // 确认没有回绕成 65436 (65536-100)
    double mn, mx;
    cv::minMaxLoc(out, &mn, &mx);
    EXPECT_EQ(mx, 0.0);
}

// 暗电流补偿随曝光时间变化
TEST(OBNodeTest, DarkCurrentVariesWithExposure) {
    isp::OBNode ob;
    // e_per_sec=1e6, dn_per_e=1.0
    // exposure=1000us=0.001s -> dc_dn = 1e6 * 0.001 * 1 = 1000
    // exposure=2000us=0.002s -> dc_dn = 1e6 * 0.002 * 1 = 2000
    ob.SetDarkCurrentCompensation(1e6, 1.0);

    // 每次用独立输入 (OB 是 in-place, 会修改输入)
    cv::Mat in1 = make_raw(4, 4, 3000, 12);
    cv::Mat in2 = make_raw(4, 4, 3000, 12);

    auto ctx1 = make_ctx(12);
    ctx1.exposure_us = 1000.0;
    cv::Mat out1;
    auto res1 = ob.process(in1, out1, ctx1);
    ASSERT_TRUE(res1.ok);
    EXPECT_EQ(out1.at<uint16_t>(0, 0), 2000); // 3000 - 1000

    auto ctx2 = make_ctx(12);
    ctx2.exposure_us = 2000.0;
    cv::Mat out2;
    auto res2 = ob.process(in2, out2, ctx2);
    ASSERT_TRUE(res2.ok);
    EXPECT_EQ(out2.at<uint16_t>(0, 0), 1000); // 3000 - 2000
}

// 边界: 全 0 输入 -> 全 0 (死黑)
TEST(OBNodeTest, BoundaryAllZero) {
    isp::OBNode ob;
    ob.SetBlackLevel(100.0);
    auto ctx = make_ctx(12);

    cv::Mat in = make_raw(4, 4, 0, 12);
    cv::Mat out;
    auto res = ob.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    cv::Mat expected(4, 4, CV_16U, cv::Scalar(0));
    EXPECT_EQ(count_diff(out, expected), 0);
}

// 边界: 全 Max_DN -> Max_DN - black_level (过曝)
TEST(OBNodeTest, BoundaryAllMaxDN) {
    isp::OBNode ob;
    ob.SetBlackLevel(100.0);
    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn(); // 4095

    cv::Mat in = make_raw(4, 4, static_cast<uint16_t>(max_dn), 12);
    cv::Mat out;
    auto res = ob.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    uint16_t expected_val = static_cast<uint16_t>(max_dn - 100);
    cv::Mat expected(4, 4, CV_16U, cv::Scalar(expected_val));
    EXPECT_EQ(count_diff(out, expected), 0);
}
