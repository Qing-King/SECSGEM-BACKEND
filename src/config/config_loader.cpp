#include "secsgem/config/config_loader.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <regex>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace secsgem::config {
namespace {

std::string trim(const std::string& value) {
    const auto begin = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    });
    const auto end = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char ch) {
        return std::isspace(ch) != 0;
    }).base();
    if (begin >= end) {
        return {};
    }
    return std::string(begin, end);
}

std::string strip_quotes(const std::string& value) {
    if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                              (value.front() == '\'' && value.back() == '\''))) {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

bool parse_bool(const std::string& value) {
    if (value == "true") {
        return true;
    }
    if (value == "false") {
        return false;
    }
    throw std::runtime_error("invalid boolean value: " + value);
}

bool is_likely_host(const std::string& value) {
    static const std::regex host_regex(R"(^[A-Za-z0-9\.\-]+$)");
    return !value.empty() && std::regex_match(value, host_regex);
}

std::unordered_map<std::string, std::string> parse_simple_yaml(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("failed to open config: " + path);
    }

    std::unordered_map<std::string, std::string> values;
    std::string section;
    std::string line;
    int line_number = 0;

    while (std::getline(input, line)) {
        ++line_number;
        const auto comment_pos = line.find('#');
        if (comment_pos != std::string::npos) {
            line = line.substr(0, comment_pos);
        }

        const auto trimmed = trim(line);
        if (trimmed.empty()) {
            continue;
        }

        const auto colon_pos = line.find(':');
        if (colon_pos == std::string::npos) {
            throw std::runtime_error("invalid yaml line " + std::to_string(line_number));
        }

        const bool section_line = line.find_first_not_of(' ') == 0 && trimmed.back() == ':';
        if (section_line) {
            section = trim(line.substr(0, colon_pos));
            continue;
        }

        if (section.empty()) {
            throw std::runtime_error("missing section before key at line " + std::to_string(line_number));
        }

        const std::string key = trim(line.substr(0, colon_pos));
        const std::string raw_value = strip_quotes(trim(line.substr(colon_pos + 1)));
        values.emplace(section + "." + key, raw_value);
    }

    return values;
}

int parse_int(const std::string& value) {
    return std::stoi(value);
}

double parse_double(const std::string& value) {
    return std::stod(value);
}

std::uint16_t parse_u16(const std::string& value, const std::string& field_name) {
    const int parsed = parse_int(value);
    if (parsed < 0 || parsed > 65535) {
        throw std::runtime_error(field_name + " must be between 0 and 65535");
    }
    return static_cast<std::uint16_t>(parsed);
}

}  // namespace

ConfigModel ConfigLoader::load(const std::string& path) {
    const auto values = parse_simple_yaml(path);
    ConfigModel config{};

    if (const auto it = values.find("equipment.ip"); it != values.end()) {
        config.equipment.ip = it->second;
    }
    if (const auto it = values.find("equipment.port"); it != values.end()) {
        config.equipment.port = static_cast<std::uint16_t>(parse_int(it->second));
    }

    if (const auto it = values.find("timeouts.t3_ms"); it != values.end()) {
        config.timeouts.t3_ms = parse_int(it->second);
    }
    if (const auto it = values.find("timeouts.t5_ms"); it != values.end()) {
        config.timeouts.t5_ms = parse_int(it->second);
    }
    if (const auto it = values.find("timeouts.t6_ms"); it != values.end()) {
        config.timeouts.t6_ms = parse_int(it->second);
    }
    if (const auto it = values.find("timeouts.t7_ms"); it != values.end()) {
        config.timeouts.t7_ms = parse_int(it->second);
    }
    if (const auto it = values.find("timeouts.t8_ms"); it != values.end()) {
        config.timeouts.t8_ms = parse_int(it->second);
    }

    if (const auto it = values.find("reconnect.enabled"); it != values.end()) {
        config.reconnect.enabled = parse_bool(it->second);
    }
    if (const auto it = values.find("reconnect.initial_delay_ms"); it != values.end()) {
        config.reconnect.initial_delay_ms = parse_int(it->second);
    }
    if (const auto it = values.find("reconnect.max_delay_ms"); it != values.end()) {
        config.reconnect.max_delay_ms = parse_int(it->second);
    }
    if (const auto it = values.find("reconnect.backoff_factor"); it != values.end()) {
        config.reconnect.backoff_factor = parse_double(it->second);
    }

    if (const auto it = values.find("logging.level"); it != values.end()) {
        config.logging.level = it->second;
    }
    if (const auto it = values.find("logging.file"); it != values.end()) {
        config.logging.file = it->second;
    }
    if (const auto it = values.find("logging.console"); it != values.end()) {
        config.logging.console = parse_bool(it->second);
    }
    if (const auto it = values.find("logging.protocol_console"); it != values.end()) {
        config.logging.protocol_console = parse_bool(it->second);
    }

    if (const auto it = values.find("secsgem.enabled"); it != values.end()) {
        config.secsgem.enabled = parse_bool(it->second);
    }
    if (const auto it = values.find("secsgem.device_id"); it != values.end()) {
        config.secsgem.device_id = parse_u16(it->second, "secsgem.device_id");
    }

    validate(config);
    return config;
}

void ConfigLoader::validate(const ConfigModel& config) {
    if (!is_likely_host(config.equipment.ip)) {
        throw std::runtime_error("invalid equipment.ip: " + config.equipment.ip);
    }
    if (config.equipment.port == 0) {
        throw std::runtime_error("equipment.port must be between 1 and 65535");
    }

    const auto validate_timeout = [](int value, const std::string& name) {
        if (value <= 0) {
            throw std::runtime_error(name + " must be > 0");
        }
    };

    validate_timeout(config.timeouts.t3_ms, "timeouts.t3_ms");
    validate_timeout(config.timeouts.t5_ms, "timeouts.t5_ms");
    validate_timeout(config.timeouts.t6_ms, "timeouts.t6_ms");
    validate_timeout(config.timeouts.t7_ms, "timeouts.t7_ms");
    validate_timeout(config.timeouts.t8_ms, "timeouts.t8_ms");

    if (config.reconnect.initial_delay_ms <= 0) {
        throw std::runtime_error("reconnect.initial_delay_ms must be > 0");
    }
    if (config.reconnect.max_delay_ms < config.reconnect.initial_delay_ms) {
        throw std::runtime_error("reconnect.max_delay_ms must be >= reconnect.initial_delay_ms");
    }
    if (config.reconnect.backoff_factor < 1.0) {
        throw std::runtime_error("reconnect.backoff_factor must be >= 1.0");
    }
    if (config.logging.file.empty()) {
        throw std::runtime_error("logging.file must not be empty");
    }

    std::filesystem::path log_path(config.logging.file);
    if (log_path.has_parent_path()) {
        std::filesystem::create_directories(log_path.parent_path());
    }
}

}  // namespace secsgem::config
