#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace secsgem::tests {

class MockEquipment {
public:
    explicit MockEquipment(std::uint16_t port);
    ~MockEquipment();

    void start();
    void stop();
    void disconnect_client();

    std::vector<std::string> transcript() const;

private:
    void server_loop();
    bool read_exact(std::uintptr_t socket_handle, std::uint8_t* buffer, std::size_t length);
    void send_frame(const std::vector<std::uint8_t>& frame);
    void handle_frame(const std::vector<std::uint8_t>& frame);

    std::uint16_t port_;
    std::atomic<bool> stop_requested_{false};
    std::thread server_thread_;
    std::uintptr_t listen_socket_{static_cast<std::uintptr_t>(-1)};
    std::uintptr_t client_socket_{static_cast<std::uintptr_t>(-1)};
    mutable std::mutex mutex_;
    std::vector<std::string> transcript_{};
};

}  // namespace secsgem::tests
