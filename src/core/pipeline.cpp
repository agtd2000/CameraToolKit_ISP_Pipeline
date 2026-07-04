// pipeline.cpp - ISP pipeline orchestrator implementation.
#include "core/pipeline.h"
#include "config/session_config.h"
#include "nodes/ob_node.h"
#include "nodes/dpc_node.h"
#include "nodes/lsc_node.h"
#include "nodes/denoise_node.h"
#include "nodes/demosaic_node.h"
#include "nodes/white_balance_node.h"
#include "nodes/ccm_node.h"
#include "nodes/tone_mapping_node.h"
#include "nodes/gamma_node.h"
#include "utils/debug_dump.h"
#include "utils/logger.h"

#include <opencv2/imgproc.hpp>
#include <chrono>
#include <algorithm>

namespace isp {

Pipeline::Pipeline() { build_default_chain(); }

void Pipeline::build_default_chain() {
    nodes_.clear();
    nodes_.push_back(std::make_shared<OBNode>());
    nodes_.push_back(std::make_shared<DPCNode>());
    nodes_.push_back(std::make_shared<LSCNode>());
    nodes_.push_back(std::make_shared<DenoiseNode>());
    nodes_.push_back(std::make_shared<DemosaicNode>());
    nodes_.push_back(std::make_shared<WhiteBalanceNode>());
    nodes_.push_back(std::make_shared<CCMNode>());
    nodes_.push_back(std::make_shared<ToneMappingNode>());
    nodes_.push_back(std::make_shared<GammaNode>());
    ISP_LOG_INFO << "Pipeline chain built: N0..N8 (" << nodes_.size() << " nodes)";
}

void Pipeline::insert_node(std::shared_ptr<ImageNode> node) {
    nodes_.push_back(std::move(node));
}

std::shared_ptr<ImageNode> Pipeline::node(NodeId id) const {
    for (const auto& n : nodes_)
        if (n->id() == id) return n;
    return nullptr;
}

void Pipeline::set_node_enabled(NodeId id, bool enabled) {
    if (auto n = node(id)) n->set_enabled(enabled);
}

// ---- Apply session config: push params into nodes ----
void Pipeline::apply_session(const SessionConfig& cfg) {
    // Snapshot the whole calib pack + flags under one lock.
    CalibrationDataPack calib;
    BitDepthConfig bd;
    double gamma_val = 2.2;
    {
        std::lock_guard<std::mutex> lk(cfg.mutex);
        calib = cfg.calib;
        bd = cfg.bit_depth;
        gamma_val = cfg.gamma.load();
    }

    // N0 OB
    if (auto n = std::dynamic_pointer_cast<OBNode>(node(NodeId::N0_OB))) {
        if (calib.scm.valid) {
            n->SetBlackLevel(calib.scm.dark_signal_dn);
            n->SetDarkCurrentCompensation(calib.scm.dark_current_e_per_sec,
                                          calib.scm.system_gain_dn_per_e);
            n->SetDarkMap(calib.scm.dark_map_2d);
            n->set_param_source(ParamSource::SCM);
        }
    }
    // N1 DPC
    if (auto n = std::dynamic_pointer_cast<DPCNode>(node(NodeId::N1_DPC))) {
        if (calib.scm.valid) {
            n->SetDarkNoise(calib.scm.dark_noise_dn);
            n->set_param_source(ParamSource::SCM);
        }
        if (calib.dpc.valid) n->SetBadPixelMap(calib.dpc.bad_pixels);
    }
    // N2 LSC
    if (auto n = std::dynamic_pointer_cast<LSCNode>(node(NodeId::N2_LSC))) {
        if (calib.lsc.valid) {
            n->SetGainMap(calib.lsc.gain_map);
            n->SetPRNUMap(calib.lsc.prnu_map);
            n->set_param_source(ParamSource::SCM);
        }
    }
    // N5 WB (ColorChar has priority over QuickCalib, docs ch.7)
    if (auto n = std::dynamic_pointer_cast<WhiteBalanceNode>(node(NodeId::N5_WB))) {
        if (calib.color_char.valid) {
            n->SetGains(calib.color_char.wb_r_gain,
                        calib.color_char.wb_g_gain,
                        calib.color_char.wb_b_gain);
            n->set_param_source(ParamSource::ColorChar);
        } else if (calib.quick_calib.valid) {
            n->SetGains(calib.quick_calib.wb_r_gain,
                        calib.quick_calib.wb_g_gain,
                        calib.quick_calib.wb_b_gain);
            n->set_param_source(ParamSource::QuickCalib);
        }
    }
    // N6 CCM
    if (auto n = std::dynamic_pointer_cast<CCMNode>(node(NodeId::N6_CCM))) {
        if (calib.color_char.valid) {
            n->SetMatrix(calib.color_char.ccm_matrix);
            n->SetOffset(calib.color_char.ccm_offset);
            n->set_param_source(ParamSource::ColorChar);
        } else if (calib.quick_calib.valid) {
            n->SetMatrix(calib.quick_calib.ccm_matrix);
            n->SetOffset(calib.quick_calib.ccm_offset);
            n->set_param_source(ParamSource::QuickCalib);
        }
    }
    // N7 Tone Mapping
    if (auto n = std::dynamic_pointer_cast<ToneMappingNode>(node(NodeId::N7_ToneMapping))) {
        double range = calib.scm.valid ? calib.scm.full_well_capacity_dn
                                       : static_cast<double>(bd.max_dn());
        if (range <= 0.0) range = static_cast<double>(bd.max_dn());
        n->SetInputRange(range);
        n->set_param_source(calib.scm.valid ? ParamSource::SCM
                                              : ParamSource::Default);
    }
    // N8 Gamma
    if (auto n = std::dynamic_pointer_cast<GammaNode>(node(NodeId::N8_Gamma))) {
        n->SetGamma(gamma_val);
    }

    // Apply enable flags.
    for (auto& n : nodes_) {
        bool en = cfg.is_node_enabled(n->id());
        n->set_enabled(en);
        n->set_param_source(cfg.node_param_source(n->id()));
    }
    ISP_LOG_INFO << "Pipeline applied session config";
}

// ---- Pre-flight dependency check (docs 33.3) ----
PreflightReport Pipeline::preflight() const {
    PreflightReport r;
    // 1. Each enabled node must have its data ready.
    for (const auto& n : nodes_) {
        if (n->enabled() && !n->data_ready()) {
            r.ok = false;
            r.blockers.push_back(std::string(n->id_name()) + " (" + n->short_name() +
                                 ") enabled but calibration data missing");
        }
    }
    // 2. Ordering constraint: N6 CCM requires N5 WB enabled (docs 5.3).
    auto wb = node(NodeId::N5_WB);
    auto ccm = node(NodeId::N6_CCM);
    if (ccm && ccm->enabled() && wb && !wb->enabled()) {
        r.ok = false;
        r.blockers.push_back("N6 CCM enabled but N5 WB disabled (CCM requires WB first)");
    }
    // 3. CCM matrix sanity (docs 15.1).
    if (ccm && ccm->enabled()) {
        std::string reason;
        if (auto c = std::dynamic_pointer_cast<CCMNode>(ccm)) {
            if (!c->ValidateMatrix(reason)) {
                r.warnings.push_back("CCM matrix check: " + reason);
            }
        }
    }
    // 4. N7 requires a positive input range.
    if (auto tm = std::dynamic_pointer_cast<ToneMappingNode>(node(NodeId::N7_ToneMapping))) {
        if (tm->enabled() && tm->input_range() <= 0.0) {
            r.ok = false;
            r.blockers.push_back("N7 ToneMapping input range <= 0");
        }
    }
    if (r.ok) ISP_LOG_INFO << "Preflight OK";
    else      ISP_LOG_WARN << "Preflight FAILED: " << r.blockers.size() << " blockers";
    return r;
}

// ---- Run the chain ----
PipelineStats Pipeline::run(const cv::Mat& input_raw, cv::Mat& output,
                            const NodeContext& ctx) {
    PipelineStats stats;
    auto t0 = std::chrono::steady_clock::now();

    if (input_raw.empty()) {
        stats.last_error = "empty input raw";
        return stats;
    }

    // Pre-flight before doing any work.
    PreflightReport pf = preflight();
    if (!pf.blockers.empty()) {
        std::string msg = "Preflight blockers: ";
        for (size_t i = 0; i < pf.blockers.size(); ++i) {
            msg += pf.blockers[i];
            if (i + 1 < pf.blockers.size()) msg += "; ";
        }
        stats.last_error = msg;
        ISP_LOG_ERROR << msg;
        return stats;
    }

    clear_intermediates();
    cv::Mat cur = input_raw.clone();  // working buffer, copied once
    if (ctx.debug_enabled) {
        intermediates_["input"] = cur.clone();
        dump_image(cur, ctx.debug_dir, "input", ctx.bit_depth);
    }

    for (auto& n : nodes_) {
        if (!n->enabled()) {
            ISP_LOG_DEBUG << n->id_name() << " bypassed";
            continue;
        }
        cv::Mat nxt;
        NodeResult nr = n->process(cur, nxt, ctx);
        stats.per_node.push_back(nr);
        if (!nr.ok) {
            stats.last_error = std::string(n->id_name()) + " failed: " + nr.message;
            ISP_LOG_ERROR << stats.last_error;
            stats.success = false;
            stats.total_ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0).count();
            return stats;
        }
        // Linear-space consistency guard (docs 32.2): no value above Max_DN,
        // no negative underflow. Only applies to 16-bit linear stages N0..N6.
        if (nxt.depth() == CV_16U && n->id() <= NodeId::N6_CCM) {
            double mn, mx;
            cv::minMaxLoc(nxt.reshape(1), &mn, &mx);
            if (mn < 0.0) {
                ISP_LOG_WARN << n->id_name() << " underflow detected min=" << mn;
            }
            if (mx > ctx.bit_depth.max_dn()) {
                ISP_LOG_WARN << n->id_name() << " overflow detected max=" << mx
                             << " > Max_DN=" << ctx.bit_depth.max_dn();
            }
        }
        if (ctx.debug_enabled) {
            intermediates_[n->id_name()] = nxt.clone();
        }
        cur = nxt;
        ISP_LOG_INFO << n->id_name() << " ok (" << nr.elapsed_ms << "ms)"
                     << " mean=" << nr.mean;
    }

    output = cur;
    stats.success = true;
    stats.total_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    ISP_LOG_INFO << "Pipeline run ok, total " << stats.total_ms << "ms";
    return stats;
}

// ---- Run up to a specific node (inclusive) ----
PipelineStats Pipeline::run_up_to(NodeId target, const cv::Mat& input_raw,
                                  cv::Mat& output, const NodeContext& ctx) {
    PipelineStats stats;
    auto t0 = std::chrono::steady_clock::now();

    if (input_raw.empty()) {
        stats.last_error = "empty input raw";
        return stats;
    }

    clear_intermediates();
    cv::Mat cur = input_raw.clone();
    if (ctx.debug_enabled) {
        intermediates_["input"] = cur.clone();
        dump_image(cur, ctx.debug_dir, "input", ctx.bit_depth);
    }

    for (auto& n : nodes_) {
        if (!n->enabled()) {
            ISP_LOG_DEBUG << n->id_name() << " bypassed";
            continue;
        }
        cv::Mat nxt;
        NodeResult nr = n->process(cur, nxt, ctx);
        stats.per_node.push_back(nr);
        if (!nr.ok) {
            stats.last_error = std::string(n->id_name()) + " failed: " + nr.message;
            ISP_LOG_ERROR << stats.last_error;
            stats.success = false;
            stats.total_ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0).count();
            return stats;
        }
        if (nxt.depth() == CV_16U && n->id() <= NodeId::N6_CCM) {
            double mn, mx;
            cv::minMaxLoc(nxt.reshape(1), &mn, &mx);
            if (mn < 0.0) {
                ISP_LOG_WARN << n->id_name() << " underflow detected min=" << mn;
            }
            if (mx > ctx.bit_depth.max_dn()) {
                ISP_LOG_WARN << n->id_name() << " overflow detected max=" << mx
                             << " > Max_DN=" << ctx.bit_depth.max_dn();
            }
        }
        if (ctx.debug_enabled) {
            intermediates_[n->id_name()] = nxt.clone();
        }
        cur = nxt;
        ISP_LOG_INFO << n->id_name() << " ok (" << nr.elapsed_ms << "ms)"
                     << " mean=" << nr.mean;

        // Stop after the target node
        if (n->id() == target) {
            break;
        }
    }

    output = cur;
    stats.success = true;
    stats.total_ms = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    ISP_LOG_INFO << "Pipeline run up to " << to_string(target)
                 << " ok, total " << stats.total_ms << "ms";
    return stats;
}

} // namespace isp
