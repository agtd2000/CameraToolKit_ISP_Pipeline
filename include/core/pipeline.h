// pipeline.h - ISP pipeline orchestrator.
//
// Owns the ordered list of nodes N0..N8 and executes them in sequence on an
// input raw image. Features:
//   * Strict node ordering (linear physical space -> linear RGB -> nonlinear).
//   * Per-node bypass (disabled nodes are skipped, data passes through).
//   * Pre-flight dependency check (fail-fast before running, see docs 33.3).
//   * Debug mode: dumps every intermediate image and stats.
//   * Thread-safe against parameter hot-updates (snapshot of params).
#pragma once

#include "core/image_node.h"
#include "core/bit_depth.h"
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace isp {

struct SessionConfig; // forward

// Pre-flight check report. Lists nodes that would fail and why.
struct PreflightReport {
    bool ok = true;
    std::vector<std::string> blockers;  // blocking errors (must not run)
    std::vector<std::string> warnings;  // non-blocking warnings
};

// Aggregated stats for one full run.
struct PipelineStats {
    double total_ms = 0.0;
    std::vector<NodeResult> per_node;   // one entry per executed node
    bool success = false;
    std::string last_error;
};

class Pipeline {
public:
    Pipeline();

    // Build the default N0..N8 node chain.
    void build_default_chain();

    // Apply a session config: push params into nodes, set enabled flags,
    // set param sources. Does NOT run.
    void apply_session(const SessionConfig& cfg);

    // Pre-flight dependency check (see docs 33.3, "Config Pre-check").
    PreflightReport preflight() const;

    // Run the chain on `input_raw` (Bayer single-channel or already-decoded).
    // `output` receives the final 8-bit sRGB image. Intermediate results are
    // available via intermediates() when debug is on.
    PipelineStats run(const cv::Mat& input_raw, cv::Mat& output,
                      const NodeContext& ctx);

    // Run up to the specified node (inclusive). Executes N0 through target node.
    // Useful for single-node debugging and calibration.
    PipelineStats run_up_to(NodeId target, const cv::Mat& input_raw,
                            cv::Mat& output, const NodeContext& ctx);

    // Node access by id (for UI property panels / status dashboard).
    std::shared_ptr<ImageNode> node(NodeId id) const;
    std::vector<std::shared_ptr<ImageNode>> nodes() const { return nodes_; }

    // Toggle bypass for a node.
    void set_node_enabled(NodeId id, bool enabled);

    // Debug intermediates: key = id_name, value = image snapshot.
    const std::map<std::string, cv::Mat>& intermediates() const { return intermediates_; }
    void clear_intermediates() { intermediates_.clear(); }

    // Reorder helper (nodes are fixed by spec, but exposed for testing).
    void insert_node(std::shared_ptr<ImageNode> node);

private:
    std::vector<std::shared_ptr<ImageNode>> nodes_;
    std::map<std::string, cv::Mat> intermediates_;
};

} // namespace isp
