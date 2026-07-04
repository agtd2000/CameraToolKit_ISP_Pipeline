// image_node.h - Abstract base class for all ISP pipeline nodes (N0..N8).
//
// Design goals (see docs chapters 14, 18, 25, 31):
//   * Virtual interface for uniform pipeline orchestration.
//   * Bit-depth agnostic processing via BitDepthConfig + template dispatch.
//   * In-place modification supported where applicable.
//   * Thread-safe parameter hot-update (std::atomic / mutex).
//   * Debug-friendly: per-node status, source tag, intermediate dump hooks.
//   * No dynamic `new` inside process(): nodes reuse ImageBufferPool.
#pragma once

#include "core/bit_depth.h"
#include "core/image_buffer_pool.h"
#include <opencv2/core.hpp>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace isp {

// Logical node id (matches docs N0..N8).
enum class NodeId : int {
    N0_OB = 0,
    N1_DPC,
    N2_LSC,
    N3_Denoise,
    N4_Demosaic,
    N5_WB,
    N6_CCM,
    N7_ToneMapping,
    N8_Gamma
};

// Status lamp for the dashboard (ASCII only per UI convention).
enum class NodeStatus : int {
    LoadedEnabled,  // green  : data present, node enabled
    DataMissing,    // red    : required calibration data missing
    Bypassed        // gray   : node disabled / bypassed
};

// Where the parameter values came from (for UI source tags).
enum class ParamSource : int {
    None,
    SCM,            // [SCM] auto from system calibration
    ColorChar,      // [ColorChar] auto from color characterization
    QuickCalib,     // [QuickCalib] auto from quick calibration
    ManualOverride, // [Manual-Override] user edited
    Default         // [Default] built-in default
};

const char* to_string(NodeId id);
const char* to_string(NodeStatus s);
const char* to_string(ParamSource s);

// Execution context handed to every node. Carries the shared pool, the
// current bit-depth descriptor, exposure time (for dark-current compensation)
// and a debug dump directory (empty = no dumping).
struct NodeContext {
    BitDepthConfig bit_depth;
    double exposure_us = 1000.0;        // current exposure time (microseconds)
    ImageBufferPool* pool = nullptr;    // shared pool (may be null in tests)
    std::string debug_dir;              // if non-empty, dump intermediates here
    bool debug_enabled = false;
};

// Result of a single node execution.
struct NodeResult {
    bool ok = false;
    std::string message;                // human-readable status / error
    double elapsed_ms = 0.0;            // processing time
    cv::Scalar mean;                    // output channel means (debug)
    cv::Scalar stddev;                  // output channel stddev (debug)
    double min_val = 0.0;
    double max_val = 0.0;
};

// Abstract base class.
class ImageNode {
public:
    explicit ImageNode(NodeId id) : id_(id) {}
    virtual ~ImageNode() = default;

    ImageNode(const ImageNode&) = delete;
    ImageNode& operator=(const ImageNode&) = delete;

    // --- identity ----------------------------------------------------------
    NodeId id() const { return id_; }
    const char* id_name() const { return to_string(id_); }
    virtual const char* name() const = 0;          // e.g. "OB (Optical Black)"
    virtual const char* short_name() const = 0;    // e.g. "OB"

    // --- state -------------------------------------------------------------
    bool enabled() const { return enabled_.load(); }
    void set_enabled(bool v) { enabled_.store(v); }

    bool bypass() const { return !enabled_.load(); }

    // Whether this node currently has all required calibration data loaded.
    virtual bool data_ready() const { return true; }

    NodeStatus status() const;
    ParamSource param_source() const { return source_.load(); }
    void set_param_source(ParamSource s) { source_.store(s); }

    // --- processing --------------------------------------------------------
    // Process `in` (read-only) producing `out`. Nodes that support in-place
    // may write back into `in` and set out to share its buffer. Must not throw
    // for valid inputs; returns NodeResult::ok=false on failure instead.
    virtual NodeResult process(const cv::Mat& in, cv::Mat& out,
                               const NodeContext& ctx) = 0;

    // Optional: dump the input/output of this node to the debug dir.
    virtual void dump_intermediate(const cv::Mat& img,
                                   const NodeContext& ctx,
                                   const char* tag) const;

protected:
    // Helper: clamp a value to the bit-depth range [0, max_dn].
    static int clamp_dn(int v, const BitDepthConfig& bd) {
        const int hi = bd.max_dn();
        return v < 0 ? 0 : (v > hi ? hi : v);
    }

    // Helper: ensure `out` has the requested type/size, reusing `in` when
    // possible (in-place) or acquiring from the pool.
    cv::Mat prepare_output(const cv::Mat& in, int type,
                           const NodeContext& ctx, bool inplace);

    NodeId id_;
    std::atomic<bool> enabled_{true};
    std::atomic<ParamSource> source_{ParamSource::Default};
    mutable std::mutex param_mutex_; // guards non-atomic params (gains, matrix...)
};

} // namespace isp
