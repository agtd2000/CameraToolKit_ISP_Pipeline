// logger.h - Lightweight thread-safe logger for the ISP pipeline.
// Provides leveled logging with timestamp, thread id and source location.
#pragma once

#include <sstream>
#include <string>
#include <mutex>
#include <atomic>
#include <cstdint>

namespace isp {

enum class LogLevel : int {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warn = 3,
    Error = 4,
    Fatal = 5
};

class Logger {
public:
    static Logger& instance();

    // Set minimum level to emit. Thread-safe.
    void set_level(LogLevel level);
    LogLevel level() const;

    // Set output file. Default writes to stderr. Pass empty to reset to stderr.
    void set_file(const std::string& path);

    // Emit one log line. Internally synchronized.
    void write(LogLevel level, const char* tag, const std::string& message);

private:
    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    std::mutex mutex_;
    std::atomic<int> level_{static_cast<int>(LogLevel::Info)};
    std::string file_path_;
};

// ---- Streaming helpers (usage: ISP_LOG_INFO << "x=" << x;) ----
class LogLine {
public:
    LogLine(LogLevel level, const char* tag, const char* file, int line);
    ~LogLine();
    template <typename T>
    LogLine& operator<<(const T& v) {
        ss_ << v;
        return *this;
    }
private:
    std::ostringstream ss_;
    LogLevel level_;
    const char* tag_;
};

} // namespace isp

#define ISP_LOG_TAG "ISP"
#define ISP_LOG(level) ::isp::LogLine(level, ISP_LOG_TAG, __FILE__, __LINE__)
#define ISP_LOG_TRACE ISP_LOG(::isp::LogLevel::Trace)
#define ISP_LOG_DEBUG ISP_LOG(::isp::LogLevel::Debug)
#define ISP_LOG_INFO  ISP_LOG(::isp::LogLevel::Info)
#define ISP_LOG_WARN  ISP_LOG(::isp::LogLevel::Warn)
#define ISP_LOG_ERROR ISP_LOG(::isp::LogLevel::Error)
#define ISP_LOG_FATAL ISP_LOG(::isp::LogLevel::Fatal)
