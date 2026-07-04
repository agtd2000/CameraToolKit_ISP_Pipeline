// session_config.cpp - In-memory session state implementation.
#include "config/session_config.h"
#include "utils/logger.h"

namespace isp {

SessionConfig::SessionConfig() {
    // Default node enable flags (docs chapter 1).
    node_enabled[NodeId::N0_OB]          = true;
    node_enabled[NodeId::N1_DPC]         = true;
    node_enabled[NodeId::N2_LSC]         = false; // requires user gain map
    node_enabled[NodeId::N3_Denoise]     = true;
    node_enabled[NodeId::N4_Demosaic]    = true;
    node_enabled[NodeId::N5_WB]          = false; // requires color char / quick calib
    node_enabled[NodeId::N6_CCM]         = false; // requires color char / quick calib
    node_enabled[NodeId::N7_ToneMapping] = true;
    node_enabled[NodeId::N8_Gamma]       = true;

    for (int i = 0; i <= static_cast<int>(NodeId::N8_Gamma); ++i) {
        node_source[static_cast<NodeId>(i)] = ParamSource::Default;
    }
}

bool SessionConfig::is_node_enabled(NodeId id) const {
    std::lock_guard<std::mutex> lk(mutex);
    auto it = node_enabled.find(id);
    return it != node_enabled.end() ? it->second : false;
}

void SessionConfig::set_node_enabled(NodeId id, bool v) {
    std::lock_guard<std::mutex> lk(mutex);
    node_enabled[id] = v;
}

ParamSource SessionConfig::node_param_source(NodeId id) const {
    std::lock_guard<std::mutex> lk(mutex);
    auto it = node_source.find(id);
    return it != node_source.end() ? it->second : ParamSource::Default;
}

void SessionConfig::set_node_param_source(NodeId id, ParamSource s) {
    std::lock_guard<std::mutex> lk(mutex);
    node_source[id] = s;
}

void SessionConfig::mark_override(const std::string& key,
                                  const std::string& value_repr) {
    std::lock_guard<std::mutex> lk(mutex);
    overrides[key] = ManualOverride{true, value_repr};
}

void SessionConfig::clear_override(const std::string& key) {
    std::lock_guard<std::mutex> lk(mutex);
    overrides.erase(key);
}

void SessionConfig::clear_all_overrides() {
    std::lock_guard<std::mutex> lk(mutex);
    overrides.clear();
}

bool SessionConfig::is_overridden(const std::string& key) const {
    std::lock_guard<std::mutex> lk(mutex);
    auto it = overrides.find(key);
    return it != overrides.end() && it->second.active;
}

bool SessionConfig::merge_color_char(const ColorCharResults& cc) {
    // Atomicity: require WB + CCM together (docs 28.3).
    if (!cc.complete()) {
        ISP_LOG_WARN << "merge_color_char rejected: incomplete (WB/CCM missing)";
        return false;
    }
    std::lock_guard<std::mutex> lk(mutex);
    calib.color_char = cc;
    calib.color_char.valid = true;
    // ColorChar overrides QuickCalib for WB/CCM (higher confidence).
    node_source[NodeId::N5_WB]  = ParamSource::ColorChar;
    node_source[NodeId::N6_CCM] = ParamSource::ColorChar;
    return true;
}

bool SessionConfig::merge_quick_calib(const QuickCalibResults& qc) {
    if (!qc.complete()) {
        ISP_LOG_WARN << "merge_quick_calib rejected: incomplete";
        return false;
    }
    std::lock_guard<std::mutex> lk(mutex);
    // Only apply if ColorChar not already loaded (priority rule, docs ch.7).
    if (!calib.color_char.valid) {
        calib.quick_calib = qc;
        calib.quick_calib.valid = true;
        node_source[NodeId::N5_WB]  = ParamSource::QuickCalib;
        node_source[NodeId::N6_CCM] = ParamSource::QuickCalib;
        node_source[NodeId::N8_Gamma] = ParamSource::QuickCalib;
        gamma.store(qc.gamma);
    } else {
        // Still record gamma from quick calib if color char lacks it.
        calib.quick_calib = qc;
        calib.quick_calib.valid = true;
        node_source[NodeId::N8_Gamma] = ParamSource::QuickCalib;
        gamma.store(qc.gamma);
    }
    return true;
}

bool SessionConfig::merge_scm(const SCMResults& scm) {
    if (!scm.valid) {
        ISP_LOG_WARN << "merge_scm rejected: invalid SCM results";
        return false;
    }
    std::lock_guard<std::mutex> lk(mutex);
    calib.scm = scm;
    node_source[NodeId::N0_OB]  = ParamSource::SCM;
    node_source[NodeId::N1_DPC] = ParamSource::SCM;
    node_source[NodeId::N7_ToneMapping] = ParamSource::SCM;
    // LSC default-disabled until gain map provided.
    return true;
}

void SessionConfig::reload_from_calib() {
    std::lock_guard<std::mutex> lk(mutex);
    overrides.clear();
    if (calib.scm.valid) {
        node_source[NodeId::N0_OB]  = ParamSource::SCM;
        node_source[NodeId::N1_DPC] = ParamSource::SCM;
        node_source[NodeId::N7_ToneMapping] = ParamSource::SCM;
    }
    if (calib.color_char.valid) {
        node_source[NodeId::N5_WB]  = ParamSource::ColorChar;
        node_source[NodeId::N6_CCM] = ParamSource::ColorChar;
    } else if (calib.quick_calib.valid) {
        node_source[NodeId::N5_WB]  = ParamSource::QuickCalib;
        node_source[NodeId::N6_CCM] = ParamSource::QuickCalib;
        node_source[NodeId::N8_Gamma] = ParamSource::QuickCalib;
        gamma.store(calib.quick_calib.gamma);
    }
    if (calib.lsc.valid)  node_source[NodeId::N2_LSC] = ParamSource::SCM;
    if (calib.dpc.valid)  node_source[NodeId::N1_DPC] = ParamSource::SCM;
    ISP_LOG_INFO << "Session reloaded from calib (overrides cleared)";
}

} // namespace isp
