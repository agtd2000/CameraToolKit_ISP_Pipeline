// toml_io.h - TOML persistence for CalibrationDataPack + SessionConfig.
//
// Provides LoadFromTOML(filepath) and SaveToTOML(filepath) using toml11.
// File schema (see config/pipeline_session.toml for the canonical example):
//
//   [bit_depth]            effective_bits, container_bits, low_aligned
//   [scm]                  dark_signal_dn, dark_current_e_per_sec, ...
//   [color_char]           wb_r_gain, wb_g_gain, wb_b_gain, ccm_matrix(9), ...
//   [quick_calib]          wb_*_gain, ccm_*, gamma
//   [lsc]                  gain_map_path, prnu_map_path
//   [dpc]                  bad_pixels (list of [x,y])
//   [pipeline]             exposure_us, gamma, node enable flags
#pragma once

#include "calibration_data.h"
#include "core/bit_depth.h"
#include "session_config.h"
#include <string>

namespace isp {

struct TomlLoadResult {
    bool ok = false;
    std::string error;          // first error encountered
    bool scm_loaded = false;
    bool color_char_loaded = false;
    bool quick_calib_loaded = false;
    bool lsc_loaded = false;
    bool dpc_loaded = false;
};

// Load a CalibrationDataPack + bit depth + pipeline flags from a TOML file.
// Atomicity rule (docs 28.3): if color_char section is present but incomplete,
// the whole color_char result is rejected (result.ok=false, error set).
TomlLoadResult LoadFromTOML(const std::string& filepath,
                            CalibrationDataPack& out_calib,
                            BitDepthConfig& out_bd,
                            SessionConfig* session = nullptr);

// Save the pack + session to a TOML file (overwrite).
bool SaveToTOML(const std::string& filepath,
                const CalibrationDataPack& calib,
                const BitDepthConfig& bd,
                const SessionConfig* session = nullptr);

} // namespace isp
