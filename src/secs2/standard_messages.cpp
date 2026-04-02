#include "secsgem/secs2/standard_messages.hpp"

#include <stdexcept>

namespace secsgem::secs2 {

Secs2Message StandardMessages::build_s1f1(std::uint32_t system_bytes) {
    return Secs2Message{1, 1, true, system_bytes, std::nullopt};
}

Secs2Message StandardMessages::build_s1f2(std::uint32_t system_bytes,
                                          const std::string& mdln,
                                          const std::string& softrev) {
    return Secs2Message{
        1,
        2,
        false,
        system_bytes,
        Secs2Item::make_list({
            Secs2Item::make_ascii(mdln),
            Secs2Item::make_ascii(softrev),
        }),
    };
}

Secs2Message StandardMessages::build_s1f14(std::uint32_t system_bytes, std::uint8_t commack) {
    return Secs2Message{
        1,
        14,
        false,
        system_bytes,
        Secs2Item::make_list({
            Secs2Item::make_binary({commack}),
            Secs2Item::make_list({}),
        }),
    };
}

Secs2Message StandardMessages::build_s1f15(std::uint32_t system_bytes) {
    return Secs2Message{1, 15, true, system_bytes, std::nullopt};
}

Secs2Message StandardMessages::build_s1f17(std::uint32_t system_bytes) {
    return Secs2Message{1, 17, true, system_bytes, std::nullopt};
}

Secs2Message StandardMessages::build_s1f13(std::uint32_t system_bytes,
                                           const std::string& mdln,
                                           const std::string& softrev) {
    if (mdln.empty() && softrev.empty()) {
        return Secs2Message{1, 13, true, system_bytes, std::nullopt};
    }

    return Secs2Message{
        1,
        13,
        true,
        system_bytes,
        Secs2Item::make_list({
            Secs2Item::make_ascii(mdln),
            Secs2Item::make_ascii(softrev),
        }),
    };
}

Secs2Message StandardMessages::build_s2f13(std::uint32_t system_bytes,
                                           const std::vector<std::uint32_t>& ecids) {
    std::vector<Secs2Item> values;
    values.reserve(ecids.size());
    for (std::uint32_t ecid : ecids) {
        values.push_back(Secs2Item::make_u4({ecid}));
    }

    return Secs2Message{
        2,
        13,
        true,
        system_bytes,
        Secs2Item::make_list(std::move(values)),
    };
}

Secs2Message StandardMessages::build_s2f15(std::uint32_t system_bytes,
                                           const std::vector<std::pair<std::uint32_t, Secs2Item>>& values) {
    std::vector<Secs2Item> pairs;
    pairs.reserve(values.size());
    for (const auto& [ecid, ecv] : values) {
        pairs.push_back(Secs2Item::make_list({
            Secs2Item::make_u4({ecid}),
            ecv,
        }));
    }

    return Secs2Message{
        2,
        15,
        true,
        system_bytes,
        Secs2Item::make_list(std::move(pairs)),
    };
}

Secs2Message StandardMessages::build_s2f41(std::uint32_t system_bytes,
                                           const std::string& rcmd,
                                           const std::vector<std::pair<std::string, std::string>>& params) {
    std::vector<Secs2Item> cp_items;
    cp_items.reserve(params.size());
    for (const auto& [name, value] : params) {
        cp_items.push_back(Secs2Item::make_list({
            Secs2Item::make_ascii(name),
            infer_ascii_or_numeric(value),
        }));
    }

    return Secs2Message{
        2,
        41,
        true,
        system_bytes,
        Secs2Item::make_list({
            Secs2Item::make_ascii(rcmd),
            Secs2Item::make_list(std::move(cp_items)),
        }),
    };
}

Secs2Message StandardMessages::build_s5f2(std::uint32_t system_bytes, std::uint8_t ackc5) {
    return Secs2Message{
        5,
        2,
        false,
        system_bytes,
        Secs2Item::make_binary({ackc5}),
    };
}

int StandardMessages::parse_ack_byte(const Secs2Message& message) {
    if (!message.root_item.has_value()) {
        throw std::runtime_error("message has no body");
    }

    const auto& item = *message.root_item;
    if (item.format() == ItemFormat::binary || item.format() == ItemFormat::u1) {
        if (item.byte_values().empty()) {
            throw std::runtime_error("ack item is empty");
        }
        return item.byte_values().front();
    }
    if (item.format() == ItemFormat::list && !item.list_items().empty()) {
        const auto& first = item.list_items().front();
        if ((first.format() == ItemFormat::binary || first.format() == ItemFormat::u1) &&
            !first.byte_values().empty()) {
            return first.byte_values().front();
        }
    }

    throw std::runtime_error("unsupported ack body");
}

}  // namespace secsgem::secs2
