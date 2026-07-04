// scm_calib.cpp - EMVA 1288 SCM calibration implementation.
#include "calib/scm_calib.h"
#include "utils/image_io.h"
#include "utils/logger.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numeric>

namespace isp {
namespace calib {

namespace fs = std::filesystem;

// ---- File helpers --------------------------------------------------------

std::vector<std::string> list_image_files(const std::string& dir) {
    std::vector<std::string> out;
    if (dir.empty() || !fs::exists(dir)) return out;
    for (auto& e : fs::directory_iterator(dir)) {
        if (!e.is_regular_file()) continue;
        auto ext = e.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        if (ext == ".png" || ext == ".tif" || ext == ".tiff" ||
            ext == ".bmp" || ext == ".jpg" || ext == ".jpeg") {
            out.push_back(e.path().string());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Load a stack of single-channel 16-bit images into a 3D structure.
// Multi-channel images are converted to grayscale (averaged) so the EMVA
// 1288 statistics operate on a single luminance plane.
// Returns false on the first load failure or shape mismatch.
static bool load_stack(const std::vector<std::string>& files,
                       std::vector<cv::Mat>& out,
                       BitDepthConfig& bd) {
    out.clear();
    out.reserve(files.size());
    for (const auto& f : files) {
        cv::Mat m = load_image(f, bd);
        if (m.empty()) return false;
        if (m.depth() != CV_16U) return false;
        // Accept multi-channel images by converting to single channel.
        if (m.channels() == 3) {
            cv::Mat gray;
            cv::cvtColor(m, gray, cv::COLOR_BGR2GRAY);
            m = gray;
        } else if (m.channels() == 4) {
            cv::Mat gray;
            cv::cvtColor(m, gray, cv::COLOR_BGRA2GRAY);
            m = gray;
        }
        if (m.channels() != 1) return false;
        if (!out.empty() && (out[0].size() != m.size())) return false;
        out.push_back(m);
    }
    return !out.empty();
}

// ---- Statistics helpers --------------------------------------------------

// Temporal mean: average over the stack axis -> single CV_64F image.
static cv::Mat temporal_mean(const std::vector<cv::Mat>& stack) {
    cv::Mat acc = cv::Mat::zeros(stack[0].size(), CV_64F);
    for (const auto& m : stack) {
        cv::Mat f;
        m.convertTo(f, CV_64F);
        acc += f;
    }
    acc /= static_cast<double>(stack.size());
    return acc;
}

// Mean temporal variance: for each pixel, variance across the stack, then
// averaged over all pixels (scalar). This is the photon-transfer signal.
static double mean_temporal_variance(const std::vector<cv::Mat>& stack,
                                     const cv::Mat& mean_img) {
    cv::Mat acc = cv::Mat::zeros(stack[0].size(), CV_64F);
    for (const auto& m : stack) {
        cv::Mat f, d;
        m.convertTo(f, CV_64F);
        d = f - mean_img;
        acc += d.mul(d);
    }
    acc /= static_cast<double>(stack.size() - 1); // unbiased
    cv::Scalar s = cv::mean(acc);
    return s[0]; // mean over all pixels
}

// Spatial stddev of an image (scalar).
static double spatial_stddev(const cv::Mat& img) {
    cv::Mat m;
    img.convertTo(m, CV_64F);
    cv::Scalar mean, sd;
    cv::meanStdDev(m, mean, sd);
    return sd[0];
}

// Spatial mean of an image (scalar).
static double spatial_mean(const cv::Mat& img) {
    cv::Scalar s = cv::mean(img);
    return s[0];
}

// ---- Linear least-squares fit: y = a + b*x -------------------------------
struct LineFit { double a = 0.0; double b = 0.0; double r2 = 0.0; };

static LineFit linfit(const std::vector<double>& xs,
                      const std::vector<double>& ys) {
    LineFit f;
    if (xs.size() < 2 || xs.size() != ys.size()) return f;
    double n = static_cast<double>(xs.size());
    double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
    for (size_t i = 0; i < xs.size(); ++i) {
        sx += xs[i]; sy += ys[i];
        sxx += xs[i] * xs[i];
        sxy += xs[i] * ys[i];
        syy += ys[i] * ys[i];
    }
    double den = n * sxx - sx * sx;
    if (std::abs(den) < 1e-12) return f;
    f.b = (n * sxy - sx * sy) / den;
    f.a = (sy - f.b * sx) / n;
    // R^2
    double s_tot = syy - sy * sy / n;
    double s_res = 0;
    for (size_t i = 0; i < xs.size(); ++i) {
        double r = ys[i] - (f.a + f.b * xs[i]);
        s_res += r * r;
    }
    if (s_tot > 1e-12) f.r2 = 1.0 - s_res / s_tot;
    return f;
}

// ---- Main calibration ----------------------------------------------------

SCMCalibReport run_scm_calibration(const SCMCalibInput& input) {
    SCMCalibReport rep;
    if (input.groups.size() < 2) {
        rep.error = "need >=2 exposure groups for photon-transfer fit";
        return rep;
    }

    // Validate each group has enough frames and load them.
    struct GroupData {
        double t_s = 0.0;
        std::vector<cv::Mat> dark;
        std::vector<cv::Mat> bright;
        cv::Mat dark_mean;
        cv::Mat bright_mean;
        double dark_mean_dn = 0.0;
        double bright_mean_dn = 0.0;
        double dark_var = 0.0;
        double bright_var = 0.0;
    };
    std::vector<GroupData> gd(input.groups.size());

    BitDepthConfig bd = input.bit_depth;
    for (size_t i = 0; i < input.groups.size(); ++i) {
        const auto& g = input.groups[i];
        if (g.exposure_us <= 0.0) {
            rep.error = "group " + std::to_string(i) + " has invalid exposure";
            return rep;
        }
        if (g.dark_files.size() < 4 || g.bright_files.size() < 4) {
            rep.error = "group " + std::to_string(i) +
                        " needs >=4 dark and >=4 bright frames";
            return rep;
        }
        gd[i].t_s = g.exposure_us * 1e-6;
        if (!load_stack(g.dark_files, gd[i].dark, bd) ||
            !load_stack(g.bright_files, gd[i].bright, bd)) {
            rep.error = "failed to load frames for group " +
                        std::to_string(i);
            return rep;
        }
        // Per-pixel temporal means.
        gd[i].dark_mean = temporal_mean(gd[i].dark);
        gd[i].bright_mean = temporal_mean(gd[i].bright);
        // Scalar means / variances.
        gd[i].dark_mean_dn = spatial_mean(gd[i].dark_mean);
        gd[i].bright_mean_dn = spatial_mean(gd[i].bright_mean);
        gd[i].dark_var = mean_temporal_variance(gd[i].dark, gd[i].dark_mean);
        gd[i].bright_var = mean_temporal_variance(gd[i].bright, gd[i].bright_mean);

        rep.exposure_s.push_back(gd[i].t_s);
        rep.dark_mean_dn.push_back(gd[i].dark_mean_dn);
        rep.dark_temporal_var.push_back(gd[i].dark_var);
        rep.bright_mean_dn.push_back(gd[i].bright_mean_dn);
        rep.bright_temporal_var.push_back(gd[i].bright_var);
    }

    // Sort groups by exposure time (ascending).
    std::vector<int> idx(gd.size());
    std::iota(idx.begin(), idx.end(), 0);
    std::sort(idx.begin(), idx.end(),
              [&](int a, int b) { return gd[a].t_s < gd[b].t_s; });

    // ---- Dark signal + dark current (dark_mean vs t) ----------------------
    std::vector<double> ts, dms;
    for (int i : idx) { ts.push_back(gd[i].t_s); dms.push_back(gd[i].dark_mean_dn); }
    LineFit dark_fit = linfit(ts, dms);
    rep.dark_offset_dn = dark_fit.a;
    rep.dark_current_dn_per_s = dark_fit.b;
    if (rep.dark_offset_dn < 0.0) rep.dark_offset_dn = 0.0;
    if (rep.dark_current_dn_per_s < 0.0) rep.dark_current_dn_per_s = 0.0;

    // ---- System gain via photon-transfer curve ----------------------------
    // signal = bright_mean - dark_mean ; var = bright_var - dark_var
    // slope of var vs signal = 1 / system_gain  =>  gain = 1 / slope
    std::vector<double> sigs, vars;
    for (int i : idx) {
        double s = gd[i].bright_mean_dn - gd[i].dark_mean_dn;
        double v = gd[i].bright_var - gd[i].dark_var;
        if (s > 0.0 && v > 0.0) { sigs.push_back(s); vars.push_back(v); }
    }
    if (sigs.size() < 2) {
        rep.error = "not enough valid points for PTC fit";
        return rep;
    }
    LineFit ptc = linfit(sigs, vars);
    // EMVA 1288: slope of temporal-variance vs signal = system_gain (DN/e-).
    // var_diff = signal * gain  =>  gain = var_diff / signal = slope.
    // If the PTC slope is non-positive (can happen with synthetic data whose
    // noise model doesn't follow Poisson statistics, or when the signal range
    // is too narrow), fall back to the single-point estimate from the
    // highest-signal group.
    double gain;
    if (ptc.b > 0.0) {
        gain = ptc.b;
    } else {
        // Single-point fallback: gain = var_diff / signal at the best point.
        double best_ratio = 0.0;
        for (size_t i = 0; i < sigs.size(); ++i) {
            if (sigs[i] > 0.0 && vars[i] > 0.0) {
                double r = vars[i] / sigs[i];
                if (r > best_ratio) best_ratio = r;
            }
        }
        if (best_ratio <= 0.0) {
            rep.error = "cannot estimate system gain (no valid PTC points)";
            return rep;
        }
        gain = best_ratio;
        ISP_LOG_WARN << "PTC fit non-positive, using single-point gain="
                     << gain << " DN/e-";
    }
    rep.system_gain_dn_per_e = gain;
    rep.dark_current_e_per_s =
        rep.dark_current_dn_per_s / rep.system_gain_dn_per_e;

    // ---- Dark noise (temporal stddev of shortest-exposure dark) ----------
    // EMVA 1288: sigma_d = sqrt(mean temporal variance) of the dark frames.
    // This is the per-pixel temporal noise, NOT the spatial stddev of the
    // averaged frame (which would be the DSNU spatial non-uniformity).
    int i_short = idx.front();
    double dark_temporal_var = gd[i_short].dark_var;
    double dark_noise = std::sqrt(std::max(0.0, dark_temporal_var));
    rep.results.dark_noise_dn = dark_noise;

    // ---- Full-well capacity ------------------------------------------------
    // Use the maximum bright_mean across groups as the practical saturation.
    // A more rigorous approach finds the variance peak, but with only 3
    // groups we take the highest non-saturated signal.
    double fw = 0.0;
    for (int i : idx) {
        // Skip obviously saturated groups (mean > 0.98 * Max_DN).
        double mx = bd.max_dn();
        if (gd[i].bright_mean_dn < 0.98 * mx &&
            gd[i].bright_mean_dn > fw) {
            fw = gd[i].bright_mean_dn;
        }
    }
    if (fw <= 0.0) fw = *std::max_element(rep.bright_mean_dn.begin(),
                                          rep.bright_mean_dn.end());
    rep.results.full_well_capacity_dn = fw;

    // ---- Dynamic range -----------------------------------------------------
    if (dark_noise > 0.0 && fw > 0.0) {
        rep.results.dynamic_range_bits =
            static_cast<int>(std::round(std::log2(fw / dark_noise)));
    } else {
        rep.results.dynamic_range_bits = bd.effective_bits;
    }

    // ---- 2D Dark Map (DSNU residual) --------------------------------------
    // dark_map_2d(x,y) = dark_short_mean(x,y) - dark_offset_dn  (CV_16S)
    cv::Mat dm;
    cv::subtract(gd[i_short].dark_mean, cv::Scalar(rep.dark_offset_dn), dm);
    dm.convertTo(dm, CV_16S);
    rep.results.dark_map_2d = dm;

    // ---- Final SCM results -------------------------------------------------
    rep.results.dark_signal_dn = rep.dark_offset_dn;     // absolute bias (t->0)
    rep.results.dark_current_e_per_sec = rep.dark_current_e_per_s;
    rep.results.system_gain_dn_per_e = rep.system_gain_dn_per_e;
    rep.results.valid = true;

    rep.ok = true;
    ISP_LOG_INFO << "SCM calib OK: offset=" << rep.dark_offset_dn
                 << " DN, dark_current=" << rep.dark_current_e_per_s
                 << " e-/s, gain=" << rep.system_gain_dn_per_e
                 << " DN/e, noise=" << dark_noise
                 << " DN, full_well=" << fw
                 << " DN, DR=" << rep.results.dynamic_range_bits << " bits";
    return rep;
}

} // namespace calib
} // namespace isp
