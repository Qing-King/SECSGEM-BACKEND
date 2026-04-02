#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "secsgem/secs2/secs2_message.hpp"

namespace secsgem::secs2 {

class StandardMessages {
public:
    static Secs2Message build_s1f1(std::uint32_t system_bytes);
    static Secs2Message build_s1f2(std::uint32_t system_bytes,
                                   const std::string& mdln,
                                   const std::string& softrev);
    static Secs2Message build_s1f14(std::uint32_t system_bytes, std::uint8_t commack = 0x00U);
    static Secs2Message build_s1f15(std::uint32_t system_bytes);
    static Secs2Message build_s1f17(std::uint32_t system_bytes);
    static Secs2Message build_s1f13(std::uint32_t system_bytes,
                                    const std::string& mdln = {},
                                    const std::string& softrev = {});
    static Secs2Message build_s2f13(std::uint32_t system_bytes,
                                    const std::vector<std::uint32_t>& ecids);
    static Secs2Message build_s2f15(std::uint32_t system_bytes,
                                    const std::vector<std::pair<std::uint32_t, Secs2Item>>& values);
    static Secs2Message build_s2f41(std::uint32_t system_bytes,
                                    const std::string& rcmd,
                                    const std::vector<std::pair<std::string, std::string>>& params);
    static Secs2Message build_s5f2(std::uint32_t system_bytes, std::uint8_t ackc5 = 0x00U);

    static int parse_ack_byte(const Secs2Message& message);
};

}  // namespace secsgem::secs2
