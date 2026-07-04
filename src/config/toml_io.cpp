// toml_io.cpp - TOML persistence using toml++ (tomlplusplus).
//
// toml++ API uses node_view + value_or; this file adapts the pipeline's
// CalibrationDataPack / SessionConfig to/from TOML.
#include "config/toml_io.h"
#include "utils/image_io.h"
#include "utils/logger.h"

#include <toml++/toml.hpp>
#include <opencv2/imgcodecs.hpp>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <filesystem>

namespace fs = std::filesystem;

namespace isp {

namespace {

using View = toml::node_view<toml::node>;

// 标量读取带默认值（整数走 int64 再转 int）
template <typename T>
T get_or(const View& v, const std::string& key, const T& def) {
    return v[key].value_or(def);
}
// 整数特化：toml++ 整数为 int64_t
template <>
int get_or<int>(const View& v, const std::string& key, const int& def) {
    auto opt = v[key].value<int64_t>();
    return opt ? static_cast<int>(*opt) : def;
}
// 布尔特化
template <>
bool get_or<bool>(const View& v, const std::string& key, const bool& def) {
    auto opt = v[key].value<bool>();
    return opt ? *opt : def;
}
// 字符串特化
template <>
std::string get_or<std::string>(const View& v, const std::string& key, const std::string& def) {
    auto opt = v[key].value<std::string>();
    return opt ? *opt : def;
}

// 必需标量读取
template <typename T>
bool get_req(const View& v, const std::string& key, T& out, std::string& err) {
    auto opt = v[key].value<T>();
    if (!opt) { err = "missing or wrong-type '" + key + "'"; return false; }
    out = *opt;
    return true;
}

cv::Matx33d read_mat3x3(const View& v, const std::string& key) {
    cv::Matx33d m = cv::Matx33d::eye();
    auto arr = v[key].as_array();
    if (!arr || arr->size() != 9) return m;
    double d[9];
    int i = 0;
    for (auto& e : *arr) d[i++] = e.value_or(0.0);
    return cv::Matx33d(d[0],d[1],d[2],d[3],d[4],d[5],d[6],d[7],d[8]);
}

cv::Vec3d read_vec3(const View& v, const std::string& key) {
    auto arr = v[key].as_array();
    if (!arr || arr->size() != 3) return cv::Vec3d(0, 0, 0);
    return cv::Vec3d((*arr)[0].value_or(0.0),
                     (*arr)[1].value_or(0.0),
                     (*arr)[2].value_or(0.0));
}

std::vector<double> mat3x3_to_vec(const cv::Matx33d& m) {
    return {m(0,0),m(0,1),m(0,2),m(1,0),m(1,1),m(1,2),m(2,0),m(2,1),m(2,2)};
}
std::vector<double> vec3_to_vec(const cv::Vec3d& v) {
    return {v[0], v[1], v[2]};
}

} // namespace

TomlLoadResult LoadFromTOML(const std::string& filepath,
                            CalibrationDataPack& out_calib,
                            BitDepthConfig& out_bd,
                            SessionConfig* session) {
    TomlLoadResult r;
    toml::parse_result root;
    try {
        root = toml::parse_file(filepath);
    } catch (const std::exception& e) {
        r.error = std::string("Failed to parse TOML: ") + e.what();
        return r;
    }

    // ---- [bit_depth] ----
    if (auto bd = root["bit_depth"]) {
        out_bd.effective_bits = get_or<int>(bd, "effective_bits", 12);
        out_bd.container_bits = get_or<int>(bd, "container_bits", 16);
        out_bd.low_aligned    = get_or<bool>(bd, "low_aligned", true);
    }

    // ---- [scm] ----
    if (auto s = root["scm"]) {
        SCMResults scm;
        scm.dark_signal_dn         = get_or<double>(s, "dark_signal_dn", 0.0);
        scm.dark_current_e_per_sec = get_or<double>(s, "dark_current_e_per_sec", 0.0);
        scm.system_gain_dn_per_e   = get_or<double>(s, "system_gain_dn_per_e", 0.0);
        scm.dark_noise_dn          = get_or<double>(s, "dark_noise_dn", 0.0);
        scm.full_well_capacity_dn  = get_or<double>(s, "full_well_capacity_dn",
                                                    static_cast<double>(out_bd.max_dn()));
        scm.dynamic_range_bits     = get_or<int>(s, "dynamic_range_bits", out_bd.effective_bits);
        std::string dm_path = get_or<std::string>(s, "dark_map_path", "");
        if (!dm_path.empty()) {
            cv::Mat dm = cv::imread(dm_path, cv::IMREAD_UNCHANGED);
            if (!dm.empty()) dm.convertTo(scm.dark_map_2d, CV_16S);
        }
        scm.valid = true;
        out_calib.scm = scm;
        r.scm_loaded = true;
    }

    // ---- [color_char] (atomic: require WB + CCM) ----
    if (auto c = root["color_char"]) {
        ColorCharResults cc;
        std::string err;
        bool have_r = get_req<double>(c, "wb_r_gain", cc.wb_r_gain, err);
        bool have_g = get_req<double>(c, "wb_g_gain", cc.wb_g_gain, err);
        bool have_b = get_req<double>(c, "wb_b_gain", cc.wb_b_gain, err);
        if (!have_r || !have_g || !have_b) {
            r.error = "[color_char] incomplete: " + err;
            ISP_LOG_WARN << "LoadFromTOML: " << r.error;
            // 原子拒绝：不部分填充 color_char
        } else {
            cc.ccm_matrix = read_mat3x3(c, "ccm_matrix");
            cc.ccm_offset = read_vec3(c, "ccm_offset");
            cc.color_temp_k = get_or<double>(c, "color_temp_k", 6500.0);
            cc.valid = true;
            out_calib.color_char = cc;
            r.color_char_loaded = true;
        }
    }

    // ---- [quick_calib] ----
    if (auto q = root["quick_calib"]) {
        QuickCalibResults qc;
        qc.wb_r_gain = get_or<double>(q, "wb_r_gain", 1.0);
        qc.wb_g_gain = get_or<double>(q, "wb_g_gain", 1.0);
        qc.wb_b_gain = get_or<double>(q, "wb_b_gain", 1.0);
        qc.ccm_matrix = read_mat3x3(q, "ccm_matrix");
        qc.ccm_offset = read_vec3(q, "ccm_offset");
        qc.gamma      = get_or<double>(q, "gamma", 2.2);
        if (qc.complete()) {
            qc.valid = true;
            out_calib.quick_calib = qc;
            r.quick_calib_loaded = true;
        } else {
            ISP_LOG_WARN << "LoadFromTOML: quick_calib incomplete, ignored";
        }
    }

    // ---- [lsc] ----
    if (auto l = root["lsc"]) {
        std::string gp = get_or<std::string>(l, "gain_map_path", "");
        std::string pp = get_or<std::string>(l, "prnu_map_path", "");
        LSCResults lsc;
        fs::path config_dir = fs::path(filepath).parent_path();
        if (!gp.empty()) {
            fs::path full_path = config_dir / gp;
            cv::Mat m = cv::imread(full_path.string(), cv::IMREAD_UNCHANGED);
            if (!m.empty()) {
                if (m.type() == CV_16U) {
                    m.convertTo(lsc.gain_map, CV_32F, 1.0 / 32768.0);
                } else {
                    m.convertTo(lsc.gain_map, CV_32F);
                }
            }
        }
        if (!pp.empty()) {
            fs::path full_path = config_dir / pp;
            cv::Mat m = cv::imread(full_path.string(), cv::IMREAD_UNCHANGED);
            if (!m.empty()) {
                if (m.type() == CV_16U) {
                    m.convertTo(lsc.prnu_map, CV_32F, 1.0 / 65535.0);
                } else {
                    m.convertTo(lsc.prnu_map, CV_32F);
                }
            }
        }
        lsc.valid = !lsc.gain_map.empty();
        out_calib.lsc = lsc;
        r.lsc_loaded = lsc.valid;
    }

    // ---- [dpc] ----
    if (auto d = root["dpc"]) {
        DeadPixelMap dpc;
        if (auto arr = d["bad_pixels"].as_array()) {
            for (auto& p : *arr) {
                if (auto sub = p.as_array(); sub && sub->size() >= 2) {
                    int x = static_cast<int>((*sub)[0].value_or<int64_t>(0));
                    int y = static_cast<int>((*sub)[1].value_or<int64_t>(0));
                    dpc.bad_pixels.emplace_back(x, y);
                }
            }
            dpc.valid = !dpc.bad_pixels.empty();
        }
        out_calib.dpc = dpc;
        r.dpc_loaded = dpc.valid;
    }

    // ---- [pipeline] runtime ----
    if (session && root["pipeline"]) {
        auto p = root["pipeline"];
        session->exposure_us.store(get_or<double>(p, "exposure_us", 1000.0));
        session->gamma.store(get_or<double>(p, "gamma", 2.2));
        session->config_path = get_or<std::string>(p, "config_path", "");
        session->raw_image_path = get_or<std::string>(p, "raw_image_path", "");
        session->calib_root_dir = get_or<std::string>(p, "calib_root_dir", "");
        if (auto ns = p["nodes"]) {
            for (int i = 0; i <= static_cast<int>(NodeId::N8_Gamma); ++i) {
                const auto id = static_cast<NodeId>(i);
                const char* nm = to_string(id);
                bool def = (id != NodeId::N2_LSC && id != NodeId::N5_WB &&
                            id != NodeId::N6_CCM);
                bool en = get_or<bool>(ns, nm, def);
                session->set_node_enabled(id, en);
            }
        }
    }

    r.ok = (r.scm_loaded || r.color_char_loaded || r.quick_calib_loaded ||
            r.lsc_loaded || r.dpc_loaded);
    if (!r.ok) r.error = "No calibration sections found in " + filepath;
    ISP_LOG_INFO << "LoadFromTOML " << filepath
                 << " ok=" << r.ok
                 << " scm=" << r.scm_loaded
                 << " cc=" << r.color_char_loaded
                 << " qc=" << r.quick_calib_loaded
                 << " lsc=" << r.lsc_loaded
                 << " dpc=" << r.dpc_loaded;
    return r;
}

bool SaveToTOML(const std::string& filepath,
                const CalibrationDataPack& calib,
                const BitDepthConfig& bd,
                const SessionConfig* session) {
    std::ostringstream ss;
    ss << "# CameraToolKit ISP Pipeline session config\n";
    ss << "# Auto-generated by SaveToTOML.\n\n";

    ss << "[bit_depth]\n";
    ss << "effective_bits = " << bd.effective_bits << "\n";
    ss << "container_bits = " << bd.container_bits << "\n";
    ss << "low_aligned = " << (bd.low_aligned ? "true" : "false") << "\n\n";

    ss << "[scm]\n";
    ss << "dark_signal_dn = " << calib.scm.dark_signal_dn << "\n";
    ss << "dark_current_e_per_sec = " << calib.scm.dark_current_e_per_sec << "\n";
    ss << "system_gain_dn_per_e = " << calib.scm.system_gain_dn_per_e << "\n";
    ss << "dark_noise_dn = " << calib.scm.dark_noise_dn << "\n";
    ss << "full_well_capacity_dn = " << calib.scm.full_well_capacity_dn << "\n";
    ss << "dynamic_range_bits = " << calib.scm.dynamic_range_bits << "\n\n";

    if (calib.color_char.valid) {
        ss << "[color_char]\n";
        ss << "wb_r_gain = " << calib.color_char.wb_r_gain << "\n";
        ss << "wb_g_gain = " << calib.color_char.wb_g_gain << "\n";
        ss << "wb_b_gain = " << calib.color_char.wb_b_gain << "\n";
        auto m = mat3x3_to_vec(calib.color_char.ccm_matrix);
        ss << "ccm_matrix = [" << m[0] << "," << m[1] << "," << m[2] << ","
           << m[3] << "," << m[4] << "," << m[5] << ","
           << m[6] << "," << m[7] << "," << m[8] << "]\n";
        auto o = vec3_to_vec(calib.color_char.ccm_offset);
        ss << "ccm_offset = [" << o[0] << "," << o[1] << "," << o[2] << "]\n";
        ss << "color_temp_k = " << calib.color_char.color_temp_k << "\n\n";
    }

    if (calib.quick_calib.valid) {
        ss << "[quick_calib]\n";
        ss << "wb_r_gain = " << calib.quick_calib.wb_r_gain << "\n";
        ss << "wb_g_gain = " << calib.quick_calib.wb_g_gain << "\n";
        ss << "wb_b_gain = " << calib.quick_calib.wb_b_gain << "\n";
        auto m = mat3x3_to_vec(calib.quick_calib.ccm_matrix);
        ss << "ccm_matrix = [" << m[0] << "," << m[1] << "," << m[2] << ","
           << m[3] << "," << m[4] << "," << m[5] << ","
           << m[6] << "," << m[7] << "," << m[8] << "]\n";
        auto o = vec3_to_vec(calib.quick_calib.ccm_offset);
        ss << "ccm_offset = [" << o[0] << "," << o[1] << "," << o[2] << "]\n";
        ss << "gamma = " << calib.quick_calib.gamma << "\n\n";
    }

    if (calib.lsc.valid) {
        ss << "[lsc]\n";
        ss << "gain_map_path = 'lsc_gain_map.png'\n";
        ss << "prnu_map_path = 'lsc_prnu_map.png'\n\n";
    }

    if (calib.dpc.valid) {
        ss << "[dpc]\n";
        ss << "bad_pixels = [";
        for (size_t i = 0; i < calib.dpc.bad_pixels.size(); ++i) {
            const auto& p = calib.dpc.bad_pixels[i];
            if (i) ss << ", ";
            ss << "[" << p.x << "," << p.y << "]";
        }
        ss << "]\n\n";
    }

    if (session) {
        ss << "[pipeline]\n";
        ss << "exposure_us = " << session->exposure_us.load() << "\n";
        ss << "gamma = " << session->gamma.load() << "\n";
        if (!session->config_path.empty()) {
            ss << "config_path = '" << session->config_path << "'\n";
        }
        if (!session->raw_image_path.empty()) {
            ss << "raw_image_path = '" << session->raw_image_path << "'\n";
        }
        if (!session->calib_root_dir.empty()) {
            ss << "calib_root_dir = '" << session->calib_root_dir << "'\n";
        }
        ss << "\n[pipeline.nodes]\n";
        for (int i = 0; i <= static_cast<int>(NodeId::N8_Gamma); ++i) {
            const auto id = static_cast<NodeId>(i);
            ss << to_string(id) << " = "
               << (session->is_node_enabled(id) ? "true" : "false") << "\n";
        }
    }

    std::ofstream f(filepath, std::ios::binary);
    if (!f) {
        ISP_LOG_ERROR << "SaveToTOML: cannot open " << filepath;
        return false;
    }
    f << ss.str();
    ISP_LOG_INFO << "SaveToTOML wrote " << filepath;

    if (calib.lsc.valid) {
        fs::path dir = fs::path(filepath).parent_path();
        std::string gain_path = (dir / "lsc_gain_map.png").string();
        std::string prnu_path = (dir / "lsc_prnu_map.png").string();
        if (!calib.lsc.gain_map.empty()) {
            cv::Mat gain_16u;
            calib.lsc.gain_map.convertTo(gain_16u, CV_16U, 32768.0);
            cv::imwrite(gain_path, gain_16u);
        }
        if (!calib.lsc.prnu_map.empty()) {
            cv::Mat prnu_16u;
            calib.lsc.prnu_map.convertTo(prnu_16u, CV_16U, 65535.0);
            cv::imwrite(prnu_path, prnu_16u);
        }
    }

    return true;
}

} // namespace isp
