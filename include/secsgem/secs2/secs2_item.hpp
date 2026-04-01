#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace secsgem::secs2 {

enum class ItemFormat : std::uint8_t {
    list,
    ascii,
    binary,
    u1,
    u2,
    u4,
    i4,
    f8
};

class Secs2Item {
public:
    static Secs2Item make_list(std::vector<Secs2Item> items);
    static Secs2Item make_ascii(std::string value);
    static Secs2Item make_binary(std::vector<std::uint8_t> value);
    static Secs2Item make_u1(std::vector<std::uint8_t> value);
    static Secs2Item make_u2(std::vector<std::uint16_t> value);
    static Secs2Item make_u4(std::vector<std::uint32_t> value);
    static Secs2Item make_i4(std::vector<std::int32_t> value);
    static Secs2Item make_f8(std::vector<double> value);

    ItemFormat format() const;
    const std::vector<Secs2Item>& list_items() const;
    const std::string& ascii_value() const;
    const std::vector<std::uint8_t>& byte_values() const;
    const std::vector<std::uint16_t>& u2_values() const;
    const std::vector<std::uint32_t>& u4_values() const;
    const std::vector<std::int32_t>& i4_values() const;
    const std::vector<double>& f8_values() const;

    std::string describe() const;
    bool operator==(const Secs2Item& other) const;

private:
    explicit Secs2Item(ItemFormat format);

    ItemFormat format_;
    std::vector<Secs2Item> list_items_{};
    std::string ascii_value_{};
    std::vector<std::uint8_t> byte_values_{};
    std::vector<std::uint16_t> u2_values_{};
    std::vector<std::uint32_t> u4_values_{};
    std::vector<std::int32_t> i4_values_{};
    std::vector<double> f8_values_{};
};

Secs2Item infer_ascii_or_numeric(const std::string& value);

}  // namespace secsgem::secs2
