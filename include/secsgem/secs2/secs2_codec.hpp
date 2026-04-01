#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "secsgem/hsms/hsms_header.hpp"
#include "secsgem/secs2/secs2_message.hpp"

namespace secsgem::secs2 {

class Secs2Codec {
public:
    static std::vector<std::uint8_t> encode(const Secs2Message& message);
    static Secs2Message decode(const std::vector<std::uint8_t>& payload,
                               const secsgem::hsms::HsmsHeader& header);
};

}  // namespace secsgem::secs2
