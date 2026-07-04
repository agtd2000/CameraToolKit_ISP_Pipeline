// image_node.cpp - Base class implementation.
#include "core/image_node.h"
#include "utils/debug_dump.h"
#include "utils/logger.h"

#include <opencv2/core.hpp>
#include <chrono>

namespace isp {

const char* to_string(NodeId id) {
    switch (id) {
        case NodeId::N0_OB:          return "N0_OB";
        case NodeId::N1_DPC:         return "N1_DPC";
        case NodeId::N2_LSC:         return "N2_LSC";
        case NodeId::N3_Denoise:     return "N3_Denoise";
        case NodeId::N4_Demosaic:    return "N4_Demosaic";
        case NodeId::N5_WB:          return "N5_WB";
        case NodeId::N6_CCM:         return "N6_CCM";
        case NodeId::N7_ToneMapping: return "N7_ToneMapping";
        case NodeId::N8_Gamma:       return "N8_Gamma";
    }
    return "Unknown";
}

const char* to_string(NodeStatus s) {
    switch (s) {
        case NodeStatus::LoadedEnabled: return "LoadedEnabled";
        case NodeStatus::DataMissing:   return "DataMissing";
        case NodeStatus::Bypassed:      return "Bypassed";
    }
    return "Unknown";
}

const char* to_string(ParamSource s) {
    switch (s) {
        case ParamSource::None:           return "None";
        case ParamSource::SCM:            return "SCM";
        case ParamSource::ColorChar:      return "ColorChar";
        case ParamSource::QuickCalib:     return "QuickCalib";
        case ParamSource::ManualOverride: return "ManualOverride";
        case ParamSource::Default:        return "Default";
    }
    return "Unknown";
}

NodeStatus ImageNode::status() const {
    if (!enabled_.load()) return NodeStatus::Bypassed;
    if (!data_ready())    return NodeStatus::DataMissing;
    return NodeStatus::LoadedEnabled;
}

cv::Mat ImageNode::prepare_output(const cv::Mat& in, int type,
                                  const NodeContext& /*ctx*/, bool inplace) {
    // In-place path: if types match, return a shallow copy of `in` so the
    // caller can overwrite it directly (avoids any allocation).
    if (inplace && in.type() == type) {
        return in;
    }
    // Otherwise allocate a fresh output Mat. Nodes that want strict
    // zero-allocation reuse should hold their own cv::Mat work member and
    // call cv::Mat::create on it (which is a no-op when size/type already
    // match) instead of going through here. The ImageBufferPool is reserved
    // for explicit ping-pong double buffering between producer/consumer
    // pairs (see DoubleBuffer) and for batch pre-allocation scenarios.
    cv::Mat out;
    out.create(in.size(), type);
    return out;
}

void ImageNode::dump_intermediate(const cv::Mat& img,
                                  const NodeContext& ctx,
                                  const char* tag) const {
    if (!ctx.debug_enabled || ctx.debug_dir.empty() || img.empty()) return;
    std::string t = std::string(to_string(id_)) + "_" + (tag ? tag : "");
    dump_image(img, ctx.debug_dir, t, ctx.bit_depth);
}

} // namespace isp
