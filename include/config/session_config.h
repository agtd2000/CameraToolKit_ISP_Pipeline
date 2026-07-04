// session_config.h - In-memory session state mirrored to/from TOML.
//
// Holds the live CalibrationDataPack plus runtime state: current exposure,
// per-node enable flags, per-node param source, manual overrides. All
// modifications are mutex-guarded; parameter hot-updates use std::atomic for
// scalar fields so the worker thread never sees torn reads (docs 13.1).
#pragma once

#include "calibration_data.h"
#include "core/image_node.h"
#include "core/bit_depth.h"
#include <atomic>
#include <map>
#include <mutex>
#include <string>

namespace isp {

// Manual override entry recorded when the user edits a value in the UI.
struct ManualOverride {
    bool active = false;
    std::string value_repr;  // human-readable stored value
};

struct SessionConfig {
    mutable std::mutex mutex;

    CalibrationDataPack calib;
    BitDepthConfig bit_depth;

    // Runtime
    std::atomic<double> exposure_us{1000.0};
    std::atomic<double> gamma{2.2};

    // Per-node enable flags
    std::map<NodeId, bool> node_enabled;
    // Per-node param source (last writer)
    std::map<NodeId, ParamSource> node_source;

    // Manual override markers (for UI highlighting, docs 33.3)
    std::map<std::string, ManualOverride> overrides;

    // Default paths for file/folder dialogs
    std::string config_path;
    std::string raw_image_path;
    std::string calib_root_dir;

    SessionConfig();

    // Snapshot helpers (lock internally).
    bool is_node_enabled(NodeId id) const;
    void set_node_enabled(NodeId id, bool v);
    ParamSource node_param_source(NodeId id) const;
    void set_node_param_source(NodeId id, ParamSource s);

    // Mark / clear manual override for a key like "wb.r_gain".
    void mark_override(const std::string& key, const std::string& value_repr);
    void clear_override(const std::string& key);
    void clear_all_overrides();
    bool is_overridden(const std::string& key) const;

    // Atomic load: reject incomplete ColorChar / QuickCalib (docs 28.3).
    // Returns false and leaves *this unchanged on rejection.
    bool merge_color_char(const ColorCharResults& cc);
    bool merge_quick_calib(const QuickCalibResults& qc);
    bool merge_scm(const SCMResults& scm);

    // Reload everything from `calib` into node params sources (clears overrides).
    void reload_from_calib();
};

} // namespace isp
