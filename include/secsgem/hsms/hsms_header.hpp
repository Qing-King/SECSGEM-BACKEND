#pragma once

#include <cstdint>
#include <string>

namespace secsgem::hsms {

struct HsmsHeader {
    std::uint16_t session_id{0};
    std::uint8_t stream{0};
    std::uint8_t function{0};
    std::uint8_t p_type{0};
    std::uint8_t s_type{0};
    std::uint32_t system_bytes{0};
    bool w_bit{false};
    std::uint8_t control_status{0};

    bool is_control_message() const;
    bool is_data_message() const;
    std::string describe() const;
};

}  // namespace secsgem::hsms
