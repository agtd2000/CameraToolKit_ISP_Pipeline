// test_scm_calib.cpp - Unit test for the SCM calibration algorithm.
//
// Generates synthetic dark/bright stacks with known EMVA 1288 parameters,
// runs run_scm_calibration, and verifies the recovered parameters match
// the ground truth within tolerance.
#include "calib/scm_calib.h"
#include "utils/image_io.h"

#include <gtest/gtest.h>
#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <filesystem>
#include <random>

namespace fs = std::filesystem;
using namespace isp;
using namespace isp::calib;

namespace {

struct TruthParams {
    double dark_offset_dn = 100.0;
    double dark_current_e_per_s = 2000.0;   // large enough to measure at 100-400ms
    double system_gain_dn_per_e = 0.08;
    double dark_noise_dn = 4.0;
    int bits = 12;
};

// Generate a synthetic dark+bright stack for one exposure time.
// The bright frames use a uniform flat signal plus shot noise.
void make_group(fs::path dark_dir, fs::path bright_dir,
                double exposure_us, int n_frames, int W, int H,
                const TruthParams& tp, std::mt19937& rng) {
    fs::create_directories(dark_dir);
    fs::create_directories(bright_dir);
    double t_s = exposure_us * 1e-6;
    double dark_mean = tp.dark_offset_dn +
                       tp.dark_current_e_per_s * tp.system_gain_dn_per_e * t_s;
    // Shot noise stddev = sqrt(signal_e) * gain  (in DN).
    // Keep bright_signal well below Max_DN to avoid saturation at 12-bit.
    // signal = 8000 * t_s, so 100ms=800, 200ms=1600, 400ms=3200 (all < 4095).
    double bright_signal = 8000.0 * t_s;
    double bright_mean = dark_mean + bright_signal;

    std::normal_distribution<double> dark_dist(dark_mean, tp.dark_noise_dn);
    // Shot noise (DN) = sqrt(signal_e) * gain = sqrt(signal/gain) * gain.
    double shot_dn = std::sqrt(bright_signal / tp.system_gain_dn_per_e)
                     * tp.system_gain_dn_per_e;
    std::normal_distribution<double> bright_dist(bright_mean,
            std::sqrt(tp.dark_noise_dn * tp.dark_noise_dn + shot_dn * shot_dn));

    int max_dn = (1 << tp.bits) - 1;
    for (int i = 0; i < n_frames; ++i) {
        cv::Mat d(H, W, CV_16U), b(H, W, CV_16U);
        for (int y = 0; y < H; ++y) {
            uint16_t* pd = d.ptr<uint16_t>(y);
            uint16_t* pb = b.ptr<uint16_t>(y);
            for (int x = 0; x < W; ++x) {
                int dv = static_cast<int>(std::round(dark_dist(rng)));
                int bv = static_cast<int>(std::round(bright_dist(rng)));
                if (dv < 0) dv = 0; if (dv > max_dn) dv = max_dn;
                if (bv < 0) bv = 0; if (bv > max_dn) bv = max_dn;
                pd[x] = static_cast<uint16_t>(dv);
                pb[x] = static_cast<uint16_t>(bv);
            }
        }
        std::string suffix = std::to_string(i + 1) + ".png";
        cv::imwrite((dark_dir / ("dark_" + std::to_string(int(exposure_us)) +
                                 "us_" + suffix)).string(), d);
        cv::imwrite((bright_dir / ("bright_" + std::to_string(int(exposure_us)) +
                                   "us_" + suffix)).string(), b);
    }
}

} // namespace

TEST(SCMCalibTest, RecoversKnownParams) {
    TruthParams tp;
    fs::path root = "test_scm_workspace";
    fs::remove_all(root);
    fs::create_directories(root);

    std::mt19937 rng(42);
    // 3 exposure groups, 8 frames each. Use 100-400ms so dark current
    // produces a measurable signal (16-64 DN, well above the 4 DN noise).
    make_group(root / "dark" / "exp_100000us", root / "bright" / "exp_100000us",
               100000.0, 8, 64, 64, tp, rng);
    make_group(root / "dark" / "exp_200000us", root / "bright" / "exp_200000us",
               200000.0, 8, 64, 64, tp, rng);
    make_group(root / "dark" / "exp_400000us", root / "bright" / "exp_400000us",
               400000.0, 8, 64, 64, tp, rng);

    SCMCalibInput in;
    in.bit_depth.effective_bits = tp.bits;
    in.bit_depth.container_bits = 16;
    in.bit_depth.low_aligned = true;
    for (double us : {100000.0, 200000.0, 400000.0}) {
        ExposureGroup g;
        g.exposure_us = us;
        std::string s = "exp_" + std::to_string(int(us)) + "us";
        g.dark_files  = list_image_files((root / "dark" / s).string());
        g.bright_files = list_image_files((root / "bright" / s).string());
        in.groups.push_back(g);
    }

    SCMCalibReport r = run_scm_calibration(in);
    ASSERT_TRUE(r.ok) << r.error;

    // Tolerances: synthetic data has noise, so allow ~15% deviation.
    EXPECT_NEAR(r.dark_offset_dn, tp.dark_offset_dn, 5.0);
    EXPECT_NEAR(r.system_gain_dn_per_e, tp.system_gain_dn_per_e,
                0.03); // 0.08 ± 0.03
    EXPECT_NEAR(r.dark_current_e_per_s, tp.dark_current_e_per_s,
                tp.dark_current_e_per_s * 0.3); // within 30%
    // dark_noise is now the temporal stddev (per-pixel, frame-to-frame),
    // which should match the truth closely.
    EXPECT_GT(r.results.dark_noise_dn, 0.0);
    EXPECT_NEAR(r.results.dark_noise_dn, tp.dark_noise_dn, 1.0);
    EXPECT_GT(r.results.full_well_capacity_dn, 0.0);
    EXPECT_GT(r.results.dynamic_range_bits, 0);
    EXPECT_FALSE(r.results.dark_map_2d.empty());
    EXPECT_TRUE(r.results.valid);

    fs::remove_all(root);
}

TEST(SCMCalibTest, RejectsInsufficientGroups) {
    SCMCalibInput in;
    in.groups.push_back({1000.0, {"a.png"}, {"b.png"}});
    SCMCalibReport r = run_scm_calibration(in);
    EXPECT_FALSE(r.ok);
    EXPECT_FALSE(r.error.empty());
}

TEST(SCMCalibTest, RejectsTooFewFrames) {
    SCMCalibInput in;
    in.groups.push_back({1000.0, {"a.png"}, {"b.png", "c.png", "d.png", "e.png"}});
    in.groups.push_back({2000.0, {"f.png"}, {"g.png", "h.png", "i.png", "j.png"}});
    SCMCalibReport r = run_scm_calibration(in);
    EXPECT_FALSE(r.ok);
    EXPECT_FALSE(r.error.empty());
}
