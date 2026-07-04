// bit_depth.cpp - BitDepthConfig helpers.
#include "core/bit_depth.h"
#include <sstream>

namespace isp {

std::string BitDepthConfig::to_string() const {
    std::ostringstream ss;
    ss << "BitDepth(effective=" << effective_bits
       << ", container=" << container_bits
       << ", low_aligned=" << (low_aligned ? "yes" : "no")
       << ", max_dn=" << max_dn() << ")";
    return ss.str();
}

} // namespace isp
