#pragma once

#include <cstdint>
#include <vector>

#include "secsgem/hsms/hsms_header.hpp"

namespace secsgem::hsms {

struct HsmsMessage {
    HsmsHeader header{};
    std::vector<std::uint8_t> payload{};
};

}  // namespace secsgem::hsms
