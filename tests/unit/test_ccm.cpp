// test_ccm.cpp - N6 Color Correction Matrix 单元测试
// 验证单位矩阵恒等、缩放矩阵钳位、ValidateMatrix 行和校验、saturate_cast 防溢出
// 文档 32.1: 浮点运算误差 < 1 LSB
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/ccm_node.h"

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

// 构造 CV_16UC3 图 (BGR)
cv::Mat make_bgr16(int H, int W, uint16_t b, uint16_t g, uint16_t r) {
    return cv::Mat(H, W, CV_16UC3, cv::Scalar(b, g, r));
}

int count_diff(const cv::Mat& a, const cv::Mat& b) {
    cv::Mat diff;
    cv::absdiff(a, b, diff);
    return cv::countNonZero(diff.reshape(1));
}
} // namespace

// 单位矩阵 + 零偏移: 输出==输入 (AbsDiff==0)
TEST(CCMNodeTest, IdentityMatrixNoChange) {
    isp::CCMNode ccm;
    ccm.SetMatrix(cv::Matx33d::eye());
    ccm.SetOffset(cv::Vec3d(0, 0, 0));
    auto ctx = make_ctx(12);

    cv::Mat in = make_bgr16(4, 4, 1000, 2000, 3000);
    cv::Mat out;
    auto res = ccm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    EXPECT_EQ(count_diff(out, in), 0);
}

// 缩放矩阵 2x: 输出==2x输入 钳位
TEST(CCMNodeTest, ScaleMatrixDouble) {
    isp::CCMNode ccm;
    ccm.SetMatrix(cv::Matx33d::eye() * 2.0);
    ccm.SetOffset(cv::Vec3d(0, 0, 0));
    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn(); // 4095

    // 输入 1000 -> 2*1000 = 2000 (未超限)
    cv::Mat in = make_bgr16(4, 4, 1000, 1000, 1000);
    cv::Mat out;
    auto res = ccm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    cv::Vec3w v = out.at<cv::Vec3w>(0, 0);
    EXPECT_EQ(v[0], 2000);
    EXPECT_EQ(v[1], 2000);
    EXPECT_EQ(v[2], 2000);

    // 输入 3000 -> 2*3000 = 6000 -> 钳到 max_dn
    cv::Mat in2 = make_bgr16(4, 4, 3000, 3000, 3000);
    cv::Mat out2;
    ASSERT_TRUE(ccm.process(in2, out2, ctx).ok);
    cv::Vec3w v2 = out2.at<cv::Vec3w>(0, 0);
    EXPECT_EQ(v2[0], static_cast<uint16_t>(max_dn));
    EXPECT_EQ(v2[1], static_cast<uint16_t>(max_dn));
    EXPECT_EQ(v2[2], static_cast<uint16_t>(max_dn));
}

// ValidateMatrix: 行和偏离 1.0 > 0.05 返回 false; 单位矩阵返回 true
TEST(CCMNodeTest, ValidateMatrixRowSum) {
    isp::CCMNode ccm;
    std::string reason;

    // 单位矩阵: 行和 = 1.0, 应通过
    ccm.SetMatrix(cv::Matx33d::eye());
    EXPECT_TRUE(ccm.ValidateMatrix(reason));

    // 2x 矩阵: 行和 = 2.0, 偏离 1.0 = 1.0 > 0.05, 应失败
    ccm.SetMatrix(cv::Matx33d::eye() * 2.0);
    EXPECT_FALSE(ccm.ValidateMatrix(reason));
    EXPECT_FALSE(reason.empty());
}

// saturate_cast 验证: 输入全 Max_DN + 大矩阵系数 -> 输出钳到 Max_DN 不溢出
TEST(CCMNodeTest, SaturateCastNoOverflow) {
    isp::CCMNode ccm;
    // 100x 矩阵: 100 * 4095 = 409500 > 65535, saturate_cast 钳到 65535, 再钳到 max_dn
    ccm.SetMatrix(cv::Matx33d::eye() * 100.0);
    ccm.SetOffset(cv::Vec3d(0, 0, 0));
    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn(); // 4095

    cv::Mat in = make_bgr16(4, 4, static_cast<uint16_t>(max_dn),
                            static_cast<uint16_t>(max_dn),
                            static_cast<uint16_t>(max_dn));
    cv::Mat out;
    auto res = ccm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    // 输出应钳到 max_dn, 不溢出
    double mn, mx;
    cv::minMaxLoc(out.reshape(1), &mn, &mx);
    EXPECT_LE(mx, static_cast<double>(max_dn));
    EXPECT_GE(mn, 0.0);
}

// 误差 < 1 LSB: 合法矩阵对整数输入的误差应为 0 或 <= 1
TEST(CCMNodeTest, PrecisionWithinOneLSB) {
    isp::CCMNode ccm;
    // 行和=1.0 的合法矩阵
    cv::Matx33d m(0.3, 0.6, 0.1,
                  0.3, 0.6, 0.1,
                  0.3, 0.6, 0.1);
    ccm.SetMatrix(m);
    ccm.SetOffset(cv::Vec3d(0, 0, 0));
    auto ctx = make_ctx(12);

    cv::Mat in = make_bgr16(2, 2, 1000, 2000, 3000);
    cv::Mat out;
    auto res = ccm.process(in, out, ctx);
    ASSERT_TRUE(res.ok);

    // 手算: vr = 0.3*1000 + 0.6*2000 + 0.1*3000 = 300+1200+300 = 1800
    // 三个通道输入不同但矩阵行相同, 故三通道输出相同
    cv::Vec3w v = out.at<cv::Vec3w>(0, 0);
    EXPECT_LE(std::abs(static_cast<int>(v[0]) - 1800), 1);
    EXPECT_LE(std::abs(static_cast<int>(v[1]) - 1800), 1);
    EXPECT_LE(std::abs(static_cast<int>(v[2]) - 1800), 1);
}
