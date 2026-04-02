#include "secsgem/app/command_dispatcher.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "secsgem/secs2/standard_messages.hpp"

namespace secsgem::app {
namespace {

constexpr const char* kDefaultHostMdln = "HOST";
constexpr const char* kDefaultHostSoftrev = "0.1.0";

std::vector<std::string> split(const std::string& line) {
    std::string sanitized = line;
    if (sanitized.size() >= 3 &&
        static_cast<unsigned char>(sanitized[0]) == 0xEF &&
        static_cast<unsigned char>(sanitized[1]) == 0xBB &&
        static_cast<unsigned char>(sanitized[2]) == 0xBF) {
        sanitized.erase(0, 3);
    }

    std::istringstream iss(sanitized);
    std::vector<std::string> tokens;
    std::string token;
    while (iss >> token) {
        tokens.push_back(token);
    }
    return tokens;
}

std::vector<std::pair<std::string, std::string>> parse_kv_params(const std::vector<std::string>& tokens,
                                                                 std::size_t start_index) {
    std::vector<std::pair<std::string, std::string>> params;
    for (std::size_t i = start_index; i < tokens.size(); ++i) {
        const auto pos = tokens[i].find('=');
        if (pos == std::string::npos) {
            throw std::runtime_error("expected k=v parameter");
        }
        params.push_back({tokens[i].substr(0, pos), tokens[i].substr(pos + 1)});
    }
    return params;
}

std::string now_string() {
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

void print_cli_message(const std::string& message) {
    std::cout << now_string() << ' ' << message << std::endl;
}

void print_response(const secsgem::secs2::Secs2Message& response) {
    std::cout << response.describe() << std::endl;
}

}  // namespace

CommandDispatcher::CommandDispatcher(HostService& host_service)
    : host_service_(host_service) {}

bool CommandDispatcher::dispatch(const std::string& line) {
    const auto tokens = split(line);
    if (tokens.empty()) {
        return true;
    }

    const auto& command = tokens.front();
    if (command == "help") {
        std::cout << help_text() << std::endl;
        return true;
    }
    if (command == "load_config") {
        if (tokens.size() < 2) {
            throw std::runtime_error("usage: load_config <path>");
        }
        host_service_.stop();
        host_service_.init(tokens[1]);
        host_service_.start();
        std::cout << "config loaded: " << tokens[1] << std::endl;
        return true;
    }
    if (command == "connect") {
        print_cli_message(host_service_.connect() ? "connect requested" : "connect failed");
        return true;
    }
    if (command == "disconnect") {
        host_service_.disconnect();
        print_cli_message("disconnected");
        return true;
    }
    if (command == "select") {
        print_cli_message(host_service_.select() ? "select ok" : "select failed");
        return true;
    }
    if (command == "deselect") {
        print_cli_message(host_service_.deselect() ? "deselect ok" : "deselect failed");
        return true;
    }
    if (command == "linktest") {
        print_cli_message(host_service_.linktest() ? "linktest ok" : "linktest failed");
        return true;
    }
    if (command == "status") {
        std::cout << host_service_.status_text() << std::endl;
        return true;
    }
    if (command == "s1f1") {
        print_response(host_service_.send_s1f1());
        return true;
    }
    if (command == "offline" || command == "s1f15") {
        print_response(host_service_.send_s1f15());
        return true;
    }
    if (command == "online" || command == "s1f17") {
        print_response(host_service_.send_s1f17());
        return true;
    }
    if (command == "s1f13") {
        const std::string mdln = tokens.size() > 1 ? tokens[1] : kDefaultHostMdln;
        const std::string softrev = tokens.size() > 2 ? tokens[2] : kDefaultHostSoftrev;
        print_response(host_service_.send_s1f13(mdln, softrev));
        return true;
    }
    if (command == "s2f13") {
        std::vector<std::uint32_t> ecids;
        for (std::size_t i = 1; i < tokens.size(); ++i) {
            ecids.push_back(static_cast<std::uint32_t>(std::stoul(tokens[i])));
        }
        print_response(host_service_.send_s2f13(ecids));
        return true;
    }
    if (command == "s2f15") {
        if (tokens.size() < 3) {
            throw std::runtime_error("usage: s2f15 <ecid> <value>");
        }
        print_response(host_service_.send_s2f15(static_cast<std::uint32_t>(std::stoul(tokens[1])), tokens[2]));
        return true;
    }
    if (command == "s2f41") {
        if (tokens.size() < 2) {
            throw std::runtime_error("usage: s2f41 <rcmd> [k=v ...]");
        }
        print_response(host_service_.send_s2f41(tokens[1], parse_kv_params(tokens, 2)));
        return true;
    }
    if (command == "quit" || command == "exit") {
        return false;
    }

    throw std::runtime_error("unknown command: " + command);
}

std::string CommandDispatcher::help_text() {
    return "help\n"
           "load_config <path>\n"
           "connect\n"
           "disconnect\n"
           "select\n"
           "deselect\n"
           "linktest\n"
           "s1f1\n"
           "offline\n"
           "s1f15\n"
           "online\n"
           "s1f17\n"
           "s1f13 [mdln softrev]\n"
           "s2f13 [ecid...]\n"
           "s2f15 <ecid> <value>\n"
           "s2f41 <rcmd> [k=v ...]\n"
           "status\n"
           "quit";
}

}  // namespace secsgem::app
