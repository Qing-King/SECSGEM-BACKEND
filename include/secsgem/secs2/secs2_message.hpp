#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "secsgem/secs2/secs2_item.hpp"

namespace secsgem::secs2 {

struct Secs2Message {
    std::uint8_t stream{0};
    std::uint8_t function{0};
    bool wbit{false};
    std::uint32_t system_bytes{0};
    std::optional<Secs2Item> root_item{};

    std::string describe() const;
};

}  // namespace secsgem::secs2
