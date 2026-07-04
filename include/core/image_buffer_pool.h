// image_buffer_pool.h - Pre-allocated image buffer pool with double buffering.
//
// Pipeline nodes must NOT dynamically `new` cv::Mat during processing. This
// pool hands out reusable buffers and supports a double-buffered front/back
// pair so a producer node and a consumer node can ping-pong without stalls.
// All operations are thread-safe.
//
// See docs chapter 14 (Memory allocation & data-flow) and chapter 23.3
// (C++ architecture, no internal dynamic new).
#pragma once

#include <opencv2/core.hpp>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

namespace isp {

struct BufferSpec {
    cv::Size size;
    int type = CV_16U;   // OpenCV Mat type
    int channels = 1;
};

// A pooled buffer wrapper. Returning it to the pool is automatic on destruction
// via PooledBuffer::release().
struct PooledBuffer {
    cv::Mat mat;
    BufferSpec spec;
    int generation = 0;

    PooledBuffer() = default;
    PooledBuffer(const BufferSpec& s) : mat(s.size.height, s.size.width, s.type),
                                        spec(s) {}
};

// Lock-guarded pool of cv::Mat buffers keyed by (size,type,channels).
class ImageBufferPool {
public:
    // Pre-allocate `count` buffers of the given spec.
    void preallocate(const BufferSpec& spec, int count);

    // Acquire one buffer. If none free, optionally grow the pool (when
    // allow_growth=true) otherwise blocks until one is returned.
    // Throws std::runtime_error if blocked and no buffer ever arrives.
    std::shared_ptr<PooledBuffer> acquire(const BufferSpec& spec,
                                          bool allow_growth = true);

    // Number of currently free buffers for a spec (debug / pre-check).
    int free_count(const BufferSpec& spec) const;

    // Total allocated buffers across all specs.
    size_t total_allocated() const;

    void clear();

private:
    struct Slot {
        BufferSpec spec;
        std::vector<std::unique_ptr<PooledBuffer>> free_list;
        int allocated = 0;
    };

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<Slot> slots_;

    Slot* find_slot(const BufferSpec& spec);
    Slot* find_or_create_slot(const BufferSpec& spec);
};

// Double-buffered ping-pong pair used between producer/consumer nodes.
// Two buffers alternate; producer writes to back while consumer reads front.
class DoubleBuffer {
public:
    DoubleBuffer() = default;
    explicit DoubleBuffer(const BufferSpec& spec, ImageBufferPool& pool);

    // Producer side: get the writable back buffer, then call swap() to publish.
    std::shared_ptr<PooledBuffer> back();
    void publish(); // swap front<->back, wakes consumers

    // Consumer side: read the current front buffer.
    std::shared_ptr<PooledBuffer> front();

    bool has_data() const { return has_data_.load(); }

private:
    ImageBufferPool* pool_ = nullptr;
    BufferSpec spec_{};
    std::shared_ptr<PooledBuffer> front_;
    std::shared_ptr<PooledBuffer> back_;
    std::atomic<bool> has_data_{false};
    mutable std::mutex mutex_;
    std::condition_variable cv_;
};

} // namespace isp
