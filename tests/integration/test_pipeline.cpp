// test_pipeline.cpp - 完整 pipeline 集成测试
// 验证 SessionConfig+SCM 应用、preflight 通过、run 成功、输出 CV_8UC3
// 线性空间一致性 (文档 32.2): 中间 16-bit 数据无负值、无超 max_dn
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "core/pipeline.h"
#include "config/session_config.h"
#include "config/calibration_data.h"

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

// 填充 SessionConfig (SessionConfig 含 mutex/atomic 不可拷贝/移动, 用引用填充)
void fill_session_with_scm(isp::SessionConfig& cfg, int bits) {
    cfg.bit_depth = isp::make_bit_depth(bits);

    isp::SCMResults scm;
    scm.valid = true;
    scm.dark_signal_dn = 50.0;          // 光学黑电平
    scm.dark_current_e_per_sec = 1.0;   // 暗电流
    scm.system_gain_dn_per_e = 0.01;    // 系统增益
    scm.dark_noise_dn = 5.0;            // 暗噪声
    scm.full_well_capacity_dn = 4095.0; // 满井
    scm.dynamic_range_bits = bits;
    cfg.merge_scm(scm);
}
} // namespace

// 完整 pipeline: apply_session + preflight 应 OK
TEST(PipelineIntegrationTest, ApplySessionAndPreflight) {
    isp::SessionConfig cfg;
    fill_session_with_scm(cfg, 12);
    isp::Pipeline pipe;
    pipe.apply_session(cfg);

    auto report = pipe.preflight();
    EXPECT_TRUE(report.ok);
    EXPECT_TRUE(report.blockers.empty());
}

// run 小 raw: stats.success==true, output 非空且 CV_8UC3
TEST(PipelineIntegrationTest, RunSmallRawSuccess) {
    isp::SessionConfig cfg;
    fill_session_with_scm(cfg, 12);
    isp::Pipeline pipe;
    pipe.apply_session(cfg);

    auto ctx = make_ctx(12);
    cv::Mat input(64, 64, CV_16U, cv::Scalar(2000));
    cv::Mat output;
    auto stats = pipe.run(input, output, ctx);

    ASSERT_TRUE(stats.success) << stats.last_error;
    ASSERT_FALSE(output.empty());
    EXPECT_EQ(output.type(), CV_8UC3);
    EXPECT_EQ(output.channels(), 3);
    EXPECT_EQ(output.rows, 64);
    EXPECT_EQ(output.cols, 64);
}

// 线性空间一致性 (文档 32.2): 中间 16-bit 数据无负值、无超 max_dn
TEST(PipelineIntegrationTest, LinearSpaceConsistency) {
    isp::SessionConfig cfg;
    fill_session_with_scm(cfg, 12);
    isp::Pipeline pipe;
    pipe.apply_session(cfg);

    auto ctx = make_ctx(12);
    ctx.debug_enabled = true; // 保存中间图到 intermediates
    const int max_dn = ctx.bit_depth.max_dn();

    cv::Mat input(64, 64, CV_16U, cv::Scalar(2000));
    cv::Mat output;
    auto stats = pipe.run(input, output, ctx);
    ASSERT_TRUE(stats.success) << stats.last_error;

    // 检查各 16U 中间图: 无负值 (uint16 不会负), 无超 max_dn
    const auto& inter = pipe.intermediates();
    ASSERT_FALSE(inter.empty());
    for (const auto& kv : inter) {
        const cv::Mat& img = kv.second;
        if (img.depth() == CV_16U) {
            double mn, mx;
            cv::minMaxLoc(img.reshape(1), &mn, &mx);
            EXPECT_GE(mn, 0.0) << "中间图 " << kv.first << " 有负值";
            EXPECT_LE(mx, static_cast<double>(max_dn))
                << "中间图 " << kv.first << " 超 max_dn=" << max_dn;
        }
    }
}

// 节点链完整性: build_default_chain 后应有 9 个节点
TEST(PipelineIntegrationTest, DefaultChainHasAllNodes) {
    isp::Pipeline pipe;
    auto nodes = pipe.nodes();
    EXPECT_EQ(nodes.size(), 9u);

    // 验证节点 id 顺序 N0..N8
    EXPECT_EQ(nodes[0]->id(), isp::NodeId::N0_OB);
    EXPECT_EQ(nodes[8]->id(), isp::NodeId::N8_Gamma);
}
