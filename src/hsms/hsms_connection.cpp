#include "secsgem/hsms/hsms_connection.hpp"

#include <array>
#include <cstring>
#include <stdexcept>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

#include "secsgem/infra/winsock_context.hpp"

namespace secsgem::hsms {
namespace {

SOCKET invalid_socket() {
    return INVALID_SOCKET;
}

SOCKET to_socket(std::uintptr_t handle) {
    return static_cast<SOCKET>(handle);
}

}  // namespace

HsmsConnection::HsmsConnection()
    : socket_handle_(static_cast<std::uintptr_t>(invalid_socket())) {}

HsmsConnection::~HsmsConnection() {
    close();
}

void HsmsConnection::set_on_connected(ConnectedHandler handler) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    on_connected_ = std::move(handler);
}

void HsmsConnection::set_on_disconnected(DisconnectedHandler handler) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    on_disconnected_ = std::move(handler);
}

void HsmsConnection::set_on_packet_received(PacketHandler handler) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    on_packet_received_ = std::move(handler);
}

bool HsmsConnection::connect(const std::string& host, std::uint16_t port) {
    close();
    secsgem::infra::WinsockContext::ensure_initialized();

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfo* result = nullptr;
    const std::string port_text = std::to_string(port);
    if (::getaddrinfo(host.c_str(), port_text.c_str(), &hints, &result) != 0) {
        return false;
    }

    SOCKET socket = invalid_socket();
    for (addrinfo* current = result; current != nullptr; current = current->ai_next) {
        socket = ::socket(current->ai_family, current->ai_socktype, current->ai_protocol);
        if (socket == invalid_socket()) {
            continue;
        }
        if (::connect(socket, current->ai_addr, static_cast<int>(current->ai_addrlen)) == 0) {
            break;
        }
        ::closesocket(socket);
        socket = invalid_socket();
    }
    ::freeaddrinfo(result);

    if (socket == invalid_socket()) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(socket_mutex_);
        socket_handle_ = static_cast<std::uintptr_t>(socket);
        stop_requested_ = false;
        connected_ = true;
    }

    read_thread_ = std::thread(&HsmsConnection::read_loop, this);

    ConnectedHandler handler;
    {
        std::lock_guard<std::mutex> lock(callback_mutex_);
        handler = on_connected_;
    }
    if (handler) {
        handler();
    }
    return true;
}

void HsmsConnection::close() {
    SOCKET socket = invalid_socket();
    bool was_connected = false;
    {
        std::lock_guard<std::mutex> lock(socket_mutex_);
        stop_requested_ = true;
        socket = to_socket(socket_handle_);
        if (socket != invalid_socket()) {
            socket_handle_ = static_cast<std::uintptr_t>(invalid_socket());
            was_connected = connected_.exchange(false);
        }
    }

    if (socket != invalid_socket()) {
        ::shutdown(socket, SD_BOTH);
        ::closesocket(socket);
    }

    if (read_thread_.joinable() && read_thread_.get_id() != std::this_thread::get_id()) {
        read_thread_.join();
    }

    if (was_connected) {
        DisconnectedHandler handler;
        {
            std::lock_guard<std::mutex> lock(callback_mutex_);
            handler = on_disconnected_;
        }
        if (handler) {
            handler();
        }
    }
}

bool HsmsConnection::send_bytes(const std::vector<std::uint8_t>& bytes) {
    std::lock_guard<std::mutex> lock(socket_mutex_);
    if (!connected_) {
        return false;
    }

    SOCKET socket = to_socket(socket_handle_);
    std::size_t total_sent = 0;
    while (total_sent < bytes.size()) {
        const int sent = ::send(socket,
                                reinterpret_cast<const char*>(bytes.data() + total_sent),
                                static_cast<int>(bytes.size() - total_sent),
                                0);
        if (sent <= 0) {
            return false;
        }
        total_sent += static_cast<std::size_t>(sent);
    }
    return true;
}

bool HsmsConnection::is_connected() const {
    return connected_;
}

void HsmsConnection::read_loop() {
    std::array<std::uint8_t, 4> length_buffer{};
    while (!stop_requested_) {
        if (!read_exact(length_buffer.data(), length_buffer.size())) {
            break;
        }

        const std::uint32_t length = (static_cast<std::uint32_t>(length_buffer[0]) << 24U) |
                                     (static_cast<std::uint32_t>(length_buffer[1]) << 16U) |
                                     (static_cast<std::uint32_t>(length_buffer[2]) << 8U) |
                                     static_cast<std::uint32_t>(length_buffer[3]);
        std::vector<std::uint8_t> frame(length + 4U);
        std::copy(length_buffer.begin(), length_buffer.end(), frame.begin());

        if (!read_exact(frame.data() + 4U, length)) {
            break;
        }

        PacketHandler handler;
        {
            std::lock_guard<std::mutex> lock(callback_mutex_);
            handler = on_packet_received_;
        }
        if (handler) {
            handler(frame);
        }
    }

    close();
}

bool HsmsConnection::read_exact(std::uint8_t* buffer, std::size_t length) {
    std::size_t total_read = 0;
    while (total_read < length && !stop_requested_) {
        SOCKET socket = invalid_socket();
        {
            std::lock_guard<std::mutex> lock(socket_mutex_);
            socket = to_socket(socket_handle_);
        }

        if (socket == invalid_socket()) {
            return false;
        }

        const int received = ::recv(socket,
                                    reinterpret_cast<char*>(buffer + total_read),
                                    static_cast<int>(length - total_read),
                                    0);
        if (received <= 0) {
            return false;
        }
        total_read += static_cast<std::size_t>(received);
    }
    return total_read == length;
}

}  // namespace secsgem::hsms
