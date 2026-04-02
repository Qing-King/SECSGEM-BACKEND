#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "secsgem/secs2/secs2_message.hpp"

namespace secsgem::tests {

class MockEquipment {
public:
    explicit MockEquipment(std::uint16_t port);
    ~MockEquipment();

    void start();
    void stop();
    void disconnect_client();
    secsgem::secs2::Secs2Message request_response_from_host(
        const secsgem::secs2::Secs2Message& request,
        std::chrono::milliseconds timeout = std::chrono::milliseconds(1500));
    secsgem::secs2::Secs2Message request_s1f1_from_host(
        std::uint32_t system_bytes = 0x701,
        std::chrono::milliseconds timeout = std::chrono::milliseconds(1500));

    std::vector<std::string> transcript() const;

private:
    void server_loop();
    bool read_exact(std::uintptr_t socket_handle, std::uint8_t* buffer, std::size_t length);
    void send_frame(const std::vector<std::uint8_t>& frame);
    void handle_frame(const std::vector<std::uint8_t>& frame);
    secsgem::secs2::Secs2Message wait_for_data_response(std::uint32_t system_bytes,
                                                        std::chrono::milliseconds timeout);

    std::uint16_t port_;
    std::atomic<bool> stop_requested_{false};
    std::thread server_thread_;
    std::uintptr_t listen_socket_{static_cast<std::uintptr_t>(-1)};
    std::uintptr_t client_socket_{static_cast<std::uintptr_t>(-1)};
    mutable std::mutex mutex_;
    std::condition_variable response_cv_{};
    std::unordered_map<std::uint32_t, secsgem::secs2::Secs2Message> data_responses_{};
    std::vector<std::string> transcript_{};
};

}  // namespace secsgem::tests
