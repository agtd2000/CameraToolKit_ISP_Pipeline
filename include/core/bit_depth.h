// bit_depth.h - Bit-depth agnostic configuration for the ISP pipeline.
//
// The pipeline must operate on 8/10/12/14/16-bit linear raw data. This header
// provides a central descriptor (BitDepthConfig) that every node queries so
// thresholds, gains and clamping limits scale automatically with the input
// bit depth. See docs chapter 25 (Bit-Depth Agnostic Architecture).
#pragma once

#include <cstdint>
#include <string>

namespace isp {

// Logical sensor bit depth descriptor.
// `Max_DN` (full-scale digital number) is derived from effective_bits.
struct BitDepthConfig {
    // Effective sensor bits actually carrying data (e.g. 12 for a 16-bit
    // container holding 12-bit data, low-aligned).
    int effective_bits = 12;

    // Container depth in memory (OpenCV Mat depth via CV_16U / CV_8U).
    // 16 -> CV_16U, 8 -> CV_8U.
    int container_bits = 16;

    // Whether the data is low-bit-aligned in its container.
    // true  : raw value v is stored as v (range [0, Max_DN])
    // false : raw value v is stored shifted to MSB of container
    bool low_aligned = true;

    // Compute the maximum DN for the effective bit depth (e.g. 12 -> 4095).
    int max_dn() const { return (1 << effective_bits) - 1; }

    // Container maximum (e.g. 16-bit -> 65535).
    int container_max() const { return (1 << container_bits) - 1; }

    // Shift a physical DN value into the container range. Used when writing
    // processed 16-bit results back into the container.
    int to_container(int dn) const {
        if (low_aligned) return dn;
        const int shift = container_bits - effective_bits;
        return dn << shift;
    }

    // Unpack a container value into physical DN [0, max_dn()].
    int from_container(int raw) const {
        if (low_aligned) return raw;
        const int shift = container_bits - effective_bits;
        return (raw + (1 << (shift - 1))) >> shift; // round
    }

    std::string to_string() const;
};

// Build a default config for a given effective bit depth.
inline BitDepthConfig make_bit_depth(int effective_bits, bool low_aligned = true) {
    BitDepthConfig c;
    c.effective_bits = effective_bits;
    c.container_bits = (effective_bits <= 8) ? 8 : 16;
    c.low_aligned = low_aligned;
    return c;
}

} // namespace isp
