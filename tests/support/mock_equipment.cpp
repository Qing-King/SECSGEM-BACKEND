#include "mock_equipment.hpp"

#include <array>
#include <algorithm>
#include <cstring>
#include <stdexcept>

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

#include "secsgem/hsms/hsms_codec.hpp"
#include "secsgem/hsms/hsms_types.hpp"
#include "secsgem/infra/winsock_context.hpp"
#include "secsgem/secs2/secs2_codec.hpp"
#include "secsgem/secs2/standard_messages.hpp"

namespace secsgem::tests {
namespace {

SOCKET invalid_socket() {
    return INVALID_SOCKET;
}

SOCKET to_socket(std::uintptr_t handle) {
    return static_cast<SOCKET>(handle);
}

std::vector<std::uint8_t> build_control_response(secsgem::hsms::HsmsSType type,
                                                 std::uint32_t system_bytes,
                                                 std::uint8_t status = 0) {
    secsgem::hsms::HsmsMessage message;
    message.header.session_id = 0;
    message.header.p_type = 0;
    message.header.s_type = static_cast<std::uint8_t>(type);
    message.header.system_bytes = system_bytes;
    message.header.control_status = status;
    return secsgem::hsms::HsmsCodec::encode(message);
}

std::vector<std::uint8_t> build_data_response(const secsgem::secs2::Secs2Message& message,
                                              std::uint16_t session_id) {
    secsgem::hsms::HsmsMessage hsms_message;
    hsms_message.header.session_id = session_id;
    hsms_message.header.stream = message.stream;
    hsms_message.header.function = message.function;
    hsms_message.header.w_bit = message.wbit;
    hsms_message.header.p_type = 0;
    hsms_message.header.s_type = 0;
    hsms_message.header.system_bytes = message.system_bytes;
    hsms_message.payload = secsgem::secs2::Secs2Codec::encode(message);
    return secsgem::hsms::HsmsCodec::encode(hsms_message);
}

std::vector<std::uint8_t> encode_mhead(const secsgem::hsms::HsmsHeader& header) {
    secsgem::hsms::HsmsMessage message;
    message.header = header;

    const auto encoded = secsgem::hsms::HsmsCodec::encode(message);
    return std::vector<std::uint8_t>(encoded.begin() + 4, encoded.begin() + 14);
}

std::vector<std::uint8_t> build_stream9_error_response(std::uint8_t function,
                                                       const secsgem::hsms::HsmsHeader& offending_header,
                                                       std::uint16_t session_id,
                                                       std::uint32_t system_bytes) {
    secsgem::secs2::Secs2Message response;
    response.stream = 9;
    response.function = function;
    response.wbit = false;
    response.system_bytes = system_bytes;
    response.root_item = secsgem::secs2::Secs2Item::make_binary(encode_mhead(offending_header));
    return build_data_response(response, session_id);
}

}  // namespace

MockEquipment::MockEquipment(std::uint16_t port)
    : port_(port) {}

MockEquipment::~MockEquipment() {
    stop();
}

void MockEquipment::start() {
    stop_requested_ = false;
    server_thread_ = std::thread(&MockEquipment::server_loop, this);
}

void MockEquipment::stop() {
    stop_requested_ = true;
    disconnect_client();

    SOCKET listen_socket = invalid_socket();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        listen_socket = to_socket(listen_socket_);
        listen_socket_ = static_cast<std::uintptr_t>(invalid_socket());
    }
    if (listen_socket != invalid_socket()) {
        ::closesocket(listen_socket);
    }

    if (server_thread_.joinable()) {
        server_thread_.join();
    }
}

void MockEquipment::disconnect_client() {
    SOCKET client_socket = invalid_socket();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        client_socket = to_socket(client_socket_);
        client_socket_ = static_cast<std::uintptr_t>(invalid_socket());
    }
    if (client_socket != invalid_socket()) {
        ::shutdown(client_socket, SD_BOTH);
        ::closesocket(client_socket);
    }
}

secsgem::secs2::Secs2Message MockEquipment::request_s1f1_from_host(
    std::uint32_t system_bytes,
    std::chrono::milliseconds timeout) {
    return request_response_from_host(
        secsgem::secs2::StandardMessages::build_s1f1(system_bytes),
        timeout);
}

secsgem::secs2::Secs2Message MockEquipment::request_response_from_host(
    const secsgem::secs2::Secs2Message& request,
    std::chrono::milliseconds timeout) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        data_responses_.erase(request.system_bytes);
    }

    send_frame(build_data_response(request, 2345));
    return wait_for_data_response(request.system_bytes, timeout);
}

std::vector<std::string> MockEquipment::transcript() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return transcript_;
}

secsgem::secs2::Secs2Message MockEquipment::wait_for_data_response(
    std::uint32_t system_bytes,
    std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> lock(mutex_);
    const bool received = response_cv_.wait_for(lock, timeout, [this, system_bytes]() {
        return data_responses_.find(system_bytes) != data_responses_.end();
    });
    if (!received) {
        throw std::runtime_error("mock equipment timed out waiting for data response");
    }

    const auto it = data_responses_.find(system_bytes);
    auto response = it->second;
    data_responses_.erase(it);
    return response;
}

void MockEquipment::server_loop() {
    secsgem::infra::WinsockContext::ensure_initialized();

    SOCKET listen_socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_socket == invalid_socket()) {
        throw std::runtime_error("mock equipment listen socket failed");
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port_);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    const int reuse = 1;
    ::setsockopt(listen_socket, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    if (::bind(listen_socket, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        ::closesocket(listen_socket);
        throw std::runtime_error("mock equipment bind failed");
    }
    if (::listen(listen_socket, 1) != 0) {
        ::closesocket(listen_socket);
        throw std::runtime_error("mock equipment listen failed");
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        listen_socket_ = static_cast<std::uintptr_t>(listen_socket);
    }

    while (!stop_requested_) {
        SOCKET client_socket = ::accept(listen_socket, nullptr, nullptr);
        if (client_socket == invalid_socket()) {
            if (stop_requested_) {
                break;
            }
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            client_socket_ = static_cast<std::uintptr_t>(client_socket);
        }

        std::array<std::uint8_t, 4> length_buffer{};
        while (!stop_requested_ && read_exact(static_cast<std::uintptr_t>(client_socket),
                                              length_buffer.data(),
                                              length_buffer.size())) {
            const std::uint32_t length = (static_cast<std::uint32_t>(length_buffer[0]) << 24U) |
                                         (static_cast<std::uint32_t>(length_buffer[1]) << 16U) |
                                         (static_cast<std::uint32_t>(length_buffer[2]) << 8U) |
                                         static_cast<std::uint32_t>(length_buffer[3]);
            std::vector<std::uint8_t> frame(length + 4U);
            std::copy(length_buffer.begin(), length_buffer.end(), frame.begin());
            if (!read_exact(static_cast<std::uintptr_t>(client_socket), frame.data() + 4U, length)) {
                break;
            }
            handle_frame(frame);
        }

        disconnect_client();
    }
}

bool MockEquipment::read_exact(std::uintptr_t socket_handle, std::uint8_t* buffer, std::size_t length) {
    std::size_t total_read = 0;
    const SOCKET socket = to_socket(socket_handle);
    while (total_read < length && !stop_requested_) {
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

void MockEquipment::send_frame(const std::vector<std::uint8_t>& frame) {
    SOCKET socket = invalid_socket();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        socket = to_socket(client_socket_);
    }
    if (socket == invalid_socket()) {
        return;
    }

    std::size_t sent_total = 0;
    while (sent_total < frame.size()) {
        const int sent = ::send(socket,
                                reinterpret_cast<const char*>(frame.data() + sent_total),
                                static_cast<int>(frame.size() - sent_total),
                                0);
        if (sent <= 0) {
            return;
        }
        sent_total += static_cast<std::size_t>(sent);
    }
}

void MockEquipment::handle_frame(const std::vector<std::uint8_t>& frame) {
    const auto message = secsgem::hsms::HsmsCodec::decode(frame);

    if (message.header.is_control_message()) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            transcript_.push_back(message.header.describe());
        }
        const auto type = static_cast<secsgem::hsms::HsmsSType>(message.header.s_type);
        if (type == secsgem::hsms::HsmsSType::select_req) {
            send_frame(build_control_response(secsgem::hsms::HsmsSType::select_rsp, message.header.system_bytes));
        } else if (type == secsgem::hsms::HsmsSType::deselect_req) {
            send_frame(build_control_response(secsgem::hsms::HsmsSType::deselect_rsp, message.header.system_bytes));
        } else if (type == secsgem::hsms::HsmsSType::linktest_req) {
            send_frame(build_control_response(secsgem::hsms::HsmsSType::linktest_rsp, message.header.system_bytes));
        } else if (type == secsgem::hsms::HsmsSType::separate_req) {
            disconnect_client();
        }
        return;
    }

    const auto secs_message = secsgem::secs2::Secs2Codec::decode(message.payload, message.header);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        transcript_.push_back(secs_message.describe());
        if (!secs_message.wbit) {
            data_responses_[secs_message.system_bytes] = secs_message;
            response_cv_.notify_all();
        }
    }

    if (!secs_message.wbit) {
        return;
    }

    if (secs_message.stream == 1 && secs_message.function == 13 && !secs_message.root_item.has_value()) {
        send_frame(build_stream9_error_response(7,
                                                message.header,
                                                message.header.session_id,
                                                message.header.system_bytes + 0x1000U));
        return;
    }

    secsgem::secs2::Secs2Message response{};
    response.system_bytes = secs_message.system_bytes;

    if (secs_message.stream == 1 && secs_message.function == 1) {
        response.stream = 1;
        response.function = 2;
        response.root_item = secsgem::secs2::Secs2Item::make_list({
            secsgem::secs2::Secs2Item::make_ascii("MOCK-EQP"),
            secsgem::secs2::Secs2Item::make_ascii("1.0.0"),
        });
    } else if (secs_message.stream == 1 && secs_message.function == 15) {
        response.stream = 1;
        response.function = 16;
        response.root_item = secsgem::secs2::Secs2Item::make_binary({0x00});
    } else if (secs_message.stream == 1 && secs_message.function == 17) {
        response.stream = 1;
        response.function = 18;
        response.root_item = secsgem::secs2::Secs2Item::make_binary({0x00});
    } else if (secs_message.stream == 1 && secs_message.function == 13) {
        response.stream = 1;
        response.function = 14;
        response.root_item = secsgem::secs2::Secs2Item::make_binary({0x00});
    } else if (secs_message.stream == 2 && secs_message.function == 13) {
        response.stream = 2;
        response.function = 14;
        std::vector<secsgem::secs2::Secs2Item> pairs;
        const auto& request_list = secs_message.root_item.has_value()
                                       ? secs_message.root_item->list_items()
                                       : std::vector<secsgem::secs2::Secs2Item>{};
        if (request_list.empty()) {
            pairs.push_back(secsgem::secs2::Secs2Item::make_list({
                secsgem::secs2::Secs2Item::make_u4({1}),
                secsgem::secs2::Secs2Item::make_ascii("100"),
            }));
        } else {
            for (const auto& ecid_item : request_list) {
                const std::uint32_t ecid = ecid_item.u4_values().front();
                pairs.push_back(secsgem::secs2::Secs2Item::make_list({
                    secsgem::secs2::Secs2Item::make_u4({ecid}),
                    secsgem::secs2::Secs2Item::make_ascii("EC-" + std::to_string(ecid)),
                }));
            }
        }
        response.root_item = secsgem::secs2::Secs2Item::make_list(std::move(pairs));
    } else if (secs_message.stream == 2 && secs_message.function == 15) {
        response.stream = 2;
        response.function = 16;
        response.root_item = secsgem::secs2::Secs2Item::make_binary({0x00});
    } else if (secs_message.stream == 2 && secs_message.function == 41) {
        response.stream = 2;
        response.function = 42;
        response.root_item = secsgem::secs2::Secs2Item::make_list({
            secsgem::secs2::Secs2Item::make_binary({0x00}),
            secsgem::secs2::Secs2Item::make_list({}),
        });
    } else {
        return;
    }

    send_frame(build_data_response(response, message.header.session_id));
}

}  // namespace secsgem::tests
