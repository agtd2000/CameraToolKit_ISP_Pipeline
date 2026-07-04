// logger.cpp - Implementation of the thread-safe logger.
#include "utils/logger.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <thread>

namespace isp {

static const char* level_name(LogLevel l) {
    switch (l) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
    }
    return "?";
}

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

Logger::Logger() = default;
Logger::~Logger() = default;

void Logger::set_level(LogLevel level) { level_.store(static_cast<int>(level)); }
LogLevel Logger::level() const { return static_cast<LogLevel>(level_.load()); }

void Logger::set_file(const std::string& path) {
    std::lock_guard<std::mutex> lk(mutex_);
    file_path_ = path;
}

void Logger::write(LogLevel level, const char* tag, const std::string& message) {
    if (static_cast<int>(level) < level_.load()) return;

    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  now.time_since_epoch()) % 1000;
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif

    std::ostringstream oss;
    oss << std::put_time(&tmv, "%H:%M:%S") << '.'
        << std::setfill('0') << std::setw(3) << ms.count()
        << " [" << level_name(level) << "] "
        << "[" << (tag ? tag : "") << "] "
        << "[tid=" << std::this_thread::get_id() << "] "
        << message << "\n";

    std::string line = oss.str();
    std::lock_guard<std::mutex> lk(mutex_);
    if (file_path_.empty()) {
        std::fwrite(line.data(), 1, line.size(), stderr);
    } else {
        std::ofstream f(file_path_, std::ios::app);
        if (f) f.write(line.data(), static_cast<std::streamsize>(line.size()));
        else   std::fwrite(line.data(), 1, line.size(), stderr);
    }
}

// ---- LogLine ----
LogLine::LogLine(LogLevel level, const char* tag, const char* file, int line)
    : level_(level), tag_(tag) {
    // Strip directory from file path
    const char* base = file;
    for (const char* p = file; *p; ++p) {
        if (*p == '/' || *p == '\\') base = p + 1;
    }
    ss_ << "[" << base << ":" << line << "] ";
}

LogLine::~LogLine() {
    try {
        Logger::instance().write(level_, tag_, ss_.str());
        if (level_ == LogLevel::Fatal) std::abort();
    } catch (...) {
        // Never throw from a log destructor.
    }
}

} // namespace isp
