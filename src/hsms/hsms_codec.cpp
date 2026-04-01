#include "secsgem/hsms/hsms_codec.hpp"

#include <sstream>
#include <stdexcept>

#include "secsgem/hsms/hsms_types.hpp"

namespace secsgem::hsms {
namespace {

std::uint32_t read_u32_be(const std::vector<std::uint8_t>& buffer, std::size_t offset) {
    return (static_cast<std::uint32_t>(buffer.at(offset)) << 24U) |
           (static_cast<std::uint32_t>(buffer.at(offset + 1)) << 16U) |
           (static_cast<std::uint32_t>(buffer.at(offset + 2)) << 8U) |
           static_cast<std::uint32_t>(buffer.at(offset + 3));
}

std::uint16_t read_u16_be(const std::vector<std::uint8_t>& buffer, std::size_t offset) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(buffer.at(offset)) << 8U) |
                                      static_cast<std::uint16_t>(buffer.at(offset + 1)));
}

void append_u32_be(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_u16_be(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

}  // namespace

std::vector<std::uint8_t> HsmsCodec::encode(const HsmsMessage& message) {
    std::vector<std::uint8_t> bytes;
    const std::uint32_t frame_length = static_cast<std::uint32_t>(10U + message.payload.size());
    bytes.reserve(frame_length + 4U);
    append_u32_be(bytes, frame_length);
    append_u16_be(bytes, message.header.session_id);

    if (message.header.is_data_message()) {
        bytes.push_back(static_cast<std::uint8_t>((message.header.w_bit ? 0x80U : 0x00U) |
                                                  (message.header.stream & 0x7FU)));
        bytes.push_back(message.header.function);
    } else {
        bytes.push_back(0x00U);
        bytes.push_back(message.header.control_status);
    }

    bytes.push_back(message.header.p_type);
    bytes.push_back(message.header.s_type);
    append_u32_be(bytes, message.header.system_bytes);
    bytes.insert(bytes.end(), message.payload.begin(), message.payload.end());
    return bytes;
}

HsmsMessage HsmsCodec::decode(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < 14U) {
        throw std::runtime_error("HSMS frame too short");
    }

    const std::uint32_t frame_length = read_u32_be(bytes, 0);
    if (frame_length + 4U != bytes.size()) {
        throw std::runtime_error("HSMS frame length mismatch");
    }

    HsmsMessage message;
    message.header.session_id = read_u16_be(bytes, 4);
    const std::uint8_t byte2 = bytes.at(6);
    const std::uint8_t byte3 = bytes.at(7);
    message.header.p_type = bytes.at(8);
    message.header.s_type = bytes.at(9);
    message.header.system_bytes = read_u32_be(bytes, 10);

    if (message.header.s_type == static_cast<std::uint8_t>(HsmsSType::data_message) &&
        message.header.p_type == 0U) {
        message.header.w_bit = (byte2 & 0x80U) != 0U;
        message.header.stream = static_cast<std::uint8_t>(byte2 & 0x7FU);
        message.header.function = byte3;
    } else {
        message.header.control_status = byte3;
    }

    message.payload.assign(bytes.begin() + 14, bytes.end());
    return message;
}

bool HsmsHeader::is_control_message() const {
    return s_type != static_cast<std::uint8_t>(HsmsSType::data_message) || p_type != 0U;
}

bool HsmsHeader::is_data_message() const {
    return !is_control_message();
}

std::string HsmsHeader::describe() const {
    std::ostringstream oss;
    if (is_data_message()) {
        oss << "Data S" << static_cast<int>(stream) << "F" << static_cast<int>(function)
            << (w_bit ? " W" : "")
            << " SID=0x" << std::hex << std::uppercase << session_id
            << " SB=0x" << system_bytes;
    } else {
        oss << "Control " << to_string(static_cast<HsmsSType>(s_type))
            << " status=" << static_cast<int>(control_status)
            << " SID=0x" << std::hex << std::uppercase << session_id
            << " SB=0x" << system_bytes;
    }
    return oss.str();
}

std::string to_string(HsmsState state) {
    switch (state) {
    case HsmsState::disconnected:
        return "DISCONNECTED";
    case HsmsState::connecting:
        return "CONNECTING";
    case HsmsState::connected_not_selected:
        return "CONNECTED_NOT_SELECTED";
    case HsmsState::selecting:
        return "SELECTING";
    case HsmsState::selected:
        return "SELECTED";
    case HsmsState::deselecting:
        return "DESELECTING";
    case HsmsState::separating:
        return "SEPARATING";
    case HsmsState::reconnect_wait:
        return "RECONNECT_WAIT";
    }
    return "UNKNOWN";
}

std::string to_string(HsmsEvent event) {
    switch (event) {
    case HsmsEvent::start:
        return "EV_START";
    case HsmsEvent::tcp_connected:
        return "EV_TCP_CONNECTED";
    case HsmsEvent::tcp_connect_fail:
        return "EV_TCP_CONNECT_FAIL";
    case HsmsEvent::select_req_sent:
        return "EV_SELECT_REQ_SENT";
    case HsmsEvent::select_rsp_ok:
        return "EV_SELECT_RSP_OK";
    case HsmsEvent::select_rsp_fail_or_timeout:
        return "EV_SELECT_RSP_FAIL_OR_TIMEOUT";
    case HsmsEvent::linktest_timer:
        return "EV_LINKTEST_TIMER";
    case HsmsEvent::linktest_rsp_timeout:
        return "EV_LINKTEST_RSP_TIMEOUT";
    case HsmsEvent::deselect_req_sent:
        return "EV_DESELECT_REQ_SENT";
    case HsmsEvent::deselect_rsp:
        return "EV_DESELECT_RSP";
    case HsmsEvent::separate_sent_or_recv:
        return "EV_SEPARATE_SENT_OR_RECV";
    case HsmsEvent::tcp_disconnected:
        return "EV_TCP_DISCONNECTED";
    case HsmsEvent::stop:
        return "EV_STOP";
    }
    return "UNKNOWN";
}

std::string to_string(HsmsSType type) {
    switch (type) {
    case HsmsSType::data_message:
        return "DATA";
    case HsmsSType::select_req:
        return "SELECT_REQ";
    case HsmsSType::select_rsp:
        return "SELECT_RSP";
    case HsmsSType::deselect_req:
        return "DESELECT_REQ";
    case HsmsSType::deselect_rsp:
        return "DESELECT_RSP";
    case HsmsSType::linktest_req:
        return "LINKTEST_REQ";
    case HsmsSType::linktest_rsp:
        return "LINKTEST_RSP";
    case HsmsSType::reject_req:
        return "REJECT_REQ";
    case HsmsSType::separate_req:
        return "SEPARATE_REQ";
    }
    return "UNKNOWN";
}

}  // namespace secsgem::hsms
