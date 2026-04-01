#pragma once

#include <fstream>
#include <mutex>
#include <string>

namespace secsgem::infra {

enum class LogLevel {
    trace = 0,
    debug = 1,
    info = 2,
    warn = 3,
    error = 4
};

class Logger {
public:
    static Logger& instance();

    void configure(LogLevel level,
                   const std::string& file_path,
                   bool enable_console = true,
                   bool enable_protocol_console = true);
    void log(LogLevel level, const std::string& message);
    void log_hsms(const std::string& message);
    void log_tcp(const std::string& message);

    LogLevel level() const;
    static std::string derive_protocol_log_path(const std::string& file_path,
                                                const std::string& channel_name);

private:
    Logger() = default;

    std::string now_string() const;
    std::string level_to_string(LogLevel level) const;

    mutable std::mutex mutex_;
    std::ofstream file_stream_;
    std::ofstream hsms_file_stream_;
    std::ofstream tcp_file_stream_;
    LogLevel level_{LogLevel::info};
    bool console_enabled_{true};
    bool protocol_console_enabled_{true};
};

LogLevel parse_log_level(const std::string& value);

void log_trace(const std::string& message);
void log_debug(const std::string& message);
void log_info(const std::string& message);
void log_warn(const std::string& message);
void log_error(const std::string& message);

}  // namespace secsgem::infra
