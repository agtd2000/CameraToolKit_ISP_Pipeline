// image_buffer_pool.cpp - Implementation of the buffer pool & double buffer.
#include "core/image_buffer_pool.h"
#include "utils/logger.h"

#include <stdexcept>

namespace isp {

// ---- Helpers to compare / hash BufferSpec ----
static bool spec_equal(const BufferSpec& a, const BufferSpec& b) {
    return a.size == b.size && a.type == b.type && a.channels == b.channels;
}

ImageBufferPool::Slot* ImageBufferPool::find_slot(const BufferSpec& spec) {
    for (auto& s : slots_)
        if (spec_equal(s.spec, spec)) return &s;
    return nullptr;
}

ImageBufferPool::Slot* ImageBufferPool::find_or_create_slot(const BufferSpec& spec) {
    if (Slot* s = find_slot(spec)) return s;
    Slot s;
    s.spec = spec;
    slots_.push_back(std::move(s));
    return &slots_.back();
}

void ImageBufferPool::preallocate(const BufferSpec& spec, int count) {
    std::lock_guard<std::mutex> lk(mutex_);
    Slot* s = find_or_create_slot(spec);
    for (int i = 0; i < count; ++i) {
        auto pb = std::make_unique<PooledBuffer>(spec);
        pb->spec = spec;
        s->free_list.push_back(std::move(pb));
        s->allocated++;
    }
    ISP_LOG_DEBUG << "Pool preallocated " << count << " buffers "
                  << spec.size.width << "x" << spec.size.height
                  << " type=" << spec.type;
}

std::shared_ptr<PooledBuffer> ImageBufferPool::acquire(const BufferSpec& spec,
                                                       bool allow_growth) {
    std::unique_lock<std::mutex> lk(mutex_);
    Slot* s = find_or_create_slot(spec);

    // If a free buffer exists, hand it out with a return-to-pool deleter.
    auto take_one = [this, s]() -> std::shared_ptr<PooledBuffer> {
        std::unique_ptr<PooledBuffer> up = std::move(s->free_list.back());
        s->free_list.pop_back();
        PooledBuffer* raw = up.release();
        // Custom deleter returns ownership to the pool.
        return std::shared_ptr<PooledBuffer>(raw, [this, s](PooledBuffer* p) {
            std::lock_guard<std::mutex> lk2(mutex_);
            s->free_list.emplace_back(p);
            cv_.notify_one();
        });
    };

    if (!s->free_list.empty()) return take_one();

    if (allow_growth) {
        ISP_LOG_DEBUG << "Pool growing by 1 for spec type=" << spec.type;
        auto pb = std::make_unique<PooledBuffer>(spec);
        pb->spec = spec;
        s->free_list.push_back(std::move(pb));
        s->allocated++;
        return take_one();
    }

    // Block until a buffer is returned.
    cv_.wait(lk, [&] { return !s->free_list.empty(); });
    return take_one();
}

int ImageBufferPool::free_count(const BufferSpec& spec) const {
    std::lock_guard<std::mutex> lk(mutex_);
    for (const auto& s : slots_) {
        if (spec_equal(s.spec, spec)) {
            return static_cast<int>(s.free_list.size());
        }
    }
    return 0;
}

size_t ImageBufferPool::total_allocated() const {
    std::lock_guard<std::mutex> lk(mutex_);
    size_t n = 0;
    for (const auto& s : slots_) n += s.allocated;
    return n;
}

void ImageBufferPool::clear() {
    std::lock_guard<std::mutex> lk(mutex_);
    slots_.clear();
}

// ---- DoubleBuffer ----
DoubleBuffer::DoubleBuffer(const BufferSpec& spec, ImageBufferPool& pool)
    : pool_(&pool), spec_(spec) {
    front_ = pool_->acquire(spec_);
    back_  = pool_->acquire(spec_);
}

std::shared_ptr<PooledBuffer> DoubleBuffer::back() {
    std::lock_guard<std::mutex> lk(mutex_);
    return back_;
}

void DoubleBuffer::publish() {
    std::lock_guard<std::mutex> lk(mutex_);
    front_.swap(back_);
    has_data_ = true;
    cv_.notify_all();
}

std::shared_ptr<PooledBuffer> DoubleBuffer::front() {
    std::unique_lock<std::mutex> lk(mutex_);
    cv_.wait(lk, [&] { return has_data_.load(); });
    return front_;
}

} // namespace isp
