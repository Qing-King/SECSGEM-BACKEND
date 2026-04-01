#pragma once

#include <cstdint>
#include <vector>

#include "secsgem/hsms/hsms_message.hpp"

namespace secsgem::hsms {

class HsmsCodec {
public:
    static std::vector<std::uint8_t> encode(const HsmsMessage& message);
    static HsmsMessage decode(const std::vector<std::uint8_t>& bytes);
};

}  // namespace secsgem::hsms
