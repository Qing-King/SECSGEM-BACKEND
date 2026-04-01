#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace secsgem::hsms {

class HsmsConnection {
public:
    using ConnectedHandler = std::function<void()>;
    using DisconnectedHandler = std::function<void()>;
    using PacketHandler = std::function<void(const std::vector<std::uint8_t>&)>;

    HsmsConnection();
    ~HsmsConnection();

    void set_on_connected(ConnectedHandler handler);
    void set_on_disconnected(DisconnectedHandler handler);
    void set_on_packet_received(PacketHandler handler);

    bool connect(const std::string& host, std::uint16_t port);
    void close();
    bool send_bytes(const std::vector<std::uint8_t>& bytes);
    bool is_connected() const;

private:
    void read_loop();
    bool read_exact(std::uint8_t* buffer, std::size_t length);

    mutable std::mutex callback_mutex_;
    ConnectedHandler on_connected_{};
    DisconnectedHandler on_disconnected_{};
    PacketHandler on_packet_received_{};

    std::mutex socket_mutex_;
    std::thread read_thread_;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> connected_{false};
    std::uintptr_t socket_handle_{static_cast<std::uintptr_t>(-1)};
};

}  // namespace secsgem::hsms
