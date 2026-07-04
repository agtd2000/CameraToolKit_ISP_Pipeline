// test_concurrency.cpp - 多线程竞态测试 (参数热更新原子性)
// 一个线程高频调用 SetBlackLevel 改参数, 另一个线程持续 process
// 验证运行若干秒不崩、无数据撕裂 (输出值在合理范围)
// 文档 13.1: 参数热更新使用 std::atomic / mutex 保证线程安全
#include "core/bit_depth.h"
#include "core/image_node.h"
#include "nodes/ob_node.h"

#include <gtest/gtest.h>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <atomic>
#include <chrono>
#include <thread>

namespace {
isp::NodeContext make_ctx(int bits) {
    isp::NodeContext ctx;
    ctx.bit_depth = isp::make_bit_depth(bits);
    ctx.exposure_us = 1000.0;
    ctx.pool = nullptr;
    ctx.debug_enabled = false;
    return ctx;
}
} // namespace

// 参数热更新 + 持续 process: 不崩, 输出在合理范围
TEST(ConcurrencyTest, ObHotUpdateNoCrash) {
    isp::OBNode ob;
    ob.SetBlackLevel(50.0);

    auto ctx = make_ctx(12);
    const int max_dn = ctx.bit_depth.max_dn(); // 4095

    std::atomic<bool> running{true};
    std::atomic<bool> crashed{false};
    std::atomic<bool> out_of_range{false};

    // 线程1: 高频调用 SetBlackLevel 改参数
    std::thread t1([&]() {
        for (int i = 0; running.load(); ++i) {
            // black_level 在 [50, 150) 范围内变化
            ob.SetBlackLevel(50.0 + static_cast<double>(i % 100));
        }
    });

    // 线程2: 持续 process, 每次用独立输入 (OB 是 in-place)
    std::thread t2([&]() {
        while (running.load()) {
            cv::Mat in(32, 32, CV_16U, cv::Scalar(2000));
            cv::Mat out;
            try {
                auto res = ob.process(in, out, ctx);
                if (res.ok) {
                    double mn, mx;
                    cv::minMaxLoc(out, &mn, &mx);
                    // 输出应在 [0, max_dn] 范围 (无数据撕裂)
                    if (mn < 0.0 || mx > static_cast<double>(max_dn)) {
                        out_of_range.store(true);
                    }
                }
            } catch (...) {
                crashed.store(true);
            }
        }
    });

    // 运行 2 秒
    std::this_thread::sleep_for(std::chrono::seconds(2));
    running.store(false);
    t1.join();
    t2.join();

    EXPECT_FALSE(crashed.load());       // 不崩
    EXPECT_FALSE(out_of_range.load());  // 无数据撕裂
}
