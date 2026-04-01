#pragma once

#include <cstdint>
#include <string>

namespace secsgem::config {

struct EquipmentConfig {
    std::string ip{"127.0.0.1"};
    std::uint16_t port{5000};
};

struct TimeoutConfig {
    int t3_ms{45000};
    int t5_ms{10000};
    int t6_ms{5000};
    int t7_ms{10000};
    int t8_ms{5000};
};

struct ReconnectConfig {
    bool enabled{true};
    int initial_delay_ms{1000};
    int max_delay_ms{30000};
    double backoff_factor{2.0};
};

struct LoggingConfig {
    std::string level{"info"};
    std::string file{"logs/host.log"};
    bool console{true};
    bool protocol_console{true};
};

struct SecsgemConfig {
    bool enabled{true};
    std::uint16_t device_id{0};
};

struct ConfigModel {
    EquipmentConfig equipment{};
    TimeoutConfig timeouts{};
    ReconnectConfig reconnect{};
    LoggingConfig logging{};
    SecsgemConfig secsgem{};
};

}  // namespace secsgem::config
