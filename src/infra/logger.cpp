#include "secsgem/infra/logger.hpp"

#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace secsgem::infra {
namespace {

std::string build_protocol_log_path(const std::string& file_path, const std::string& channel_name) {
    std::filesystem::path path(file_path);
    const std::string extension = path.has_extension() ? path.extension().string() : ".log";
    const std::string stem = path.has_stem() ? path.stem().string() : path.filename().string();
    const std::filesystem::path file_name = stem + "." + channel_name + extension;
    if (path.has_parent_path()) {
        return (path.parent_path() / file_name).string();
    }
    return file_name.string();
}

void open_log_stream(std::ofstream& stream, const std::string& file_path) {
    std::filesystem::path path(file_path);
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }

    stream.close();
    stream.open(file_path, std::ios::app);
    if (!stream) {
        throw std::runtime_error("failed to open log file: " + file_path);
    }
}

}  // namespace

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

void Logger::configure(LogLevel level,
                       const std::string& file_path,
                       bool enable_console,
                       bool enable_protocol_console) {
    std::lock_guard<std::mutex> lock(mutex_);
    level_ = level;
    console_enabled_ = enable_console;
    protocol_console_enabled_ = enable_protocol_console;

    open_log_stream(file_stream_, file_path);
    open_log_stream(hsms_file_stream_, derive_protocol_log_path(file_path, "hsms"));
    open_log_stream(tcp_file_stream_, derive_protocol_log_path(file_path, "tcp"));
}

void Logger::log(LogLevel level, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (static_cast<int>(level) < static_cast<int>(level_)) {
        return;
    }

    const std::string line = now_string() + " [" + level_to_string(level) + "] " + message;
    if (console_enabled_) {
        std::cout << line << std::endl;
    }
    if (file_stream_) {
        file_stream_ << line << std::endl;
        file_stream_.flush();
    }
}

void Logger::log_hsms(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string line = now_string() + " [HSMS] " + message;
    if (protocol_console_enabled_) {
        std::cout << line << std::endl;
    }
    if (hsms_file_stream_) {
        hsms_file_stream_ << line << std::endl;
        hsms_file_stream_.flush();
    }
}

void Logger::log_tcp(const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string line = now_string() + " [TCP] " + message;
    if (protocol_console_enabled_) {
        std::cout << line << std::endl;
    }
    if (tcp_file_stream_) {
        tcp_file_stream_ << line << std::endl;
        tcp_file_stream_.flush();
    }
}

LogLevel Logger::level() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return level_;
}

std::string Logger::derive_protocol_log_path(const std::string& file_path,
                                             const std::string& channel_name) {
    return build_protocol_log_path(file_path, channel_name);
}

std::string Logger::now_string() const {
    const auto now = std::chrono::system_clock::now();
    const auto time_value = std::chrono::system_clock::to_time_t(now);
    std::tm local_time{};
#ifdef _WIN32
    localtime_s(&local_time, &time_value);
#else
    localtime_r(&time_value, &local_time);
#endif

    std::ostringstream oss;
    oss << std::put_time(&local_time, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

std::string Logger::level_to_string(LogLevel level) const {
    switch (level) {
    case LogLevel::trace:
        return "TRACE";
    case LogLevel::debug:
        return "DEBUG";
    case LogLevel::info:
        return "INFO";
    case LogLevel::warn:
        return "WARN";
    case LogLevel::error:
        return "ERROR";
    }
    return "UNKNOWN";
}

LogLevel parse_log_level(const std::string& value) {
    if (value == "trace") {
        return LogLevel::trace;
    }
    if (value == "debug") {
        return LogLevel::debug;
    }
    if (value == "info") {
        return LogLevel::info;
    }
    if (value == "warn") {
        return LogLevel::warn;
    }
    if (value == "error") {
        return LogLevel::error;
    }
    throw std::runtime_error("unknown log level: " + value);
}

void log_trace(const std::string& message) {
    Logger::instance().log(LogLevel::trace, message);
}

void log_debug(const std::string& message) {
    Logger::instance().log(LogLevel::debug, message);
}

void log_info(const std::string& message) {
    Logger::instance().log(LogLevel::info, message);
}

void log_warn(const std::string& message) {
    Logger::instance().log(LogLevel::warn, message);
}

void log_error(const std::string& message) {
    Logger::instance().log(LogLevel::error, message);
}

}  // namespace secsgem::infra
