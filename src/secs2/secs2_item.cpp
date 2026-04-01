#include "secsgem/secs2/secs2_item.hpp"

#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace secsgem::secs2 {

Secs2Item::Secs2Item(ItemFormat format)
    : format_(format) {}

Secs2Item Secs2Item::make_list(std::vector<Secs2Item> items) {
    Secs2Item item(ItemFormat::list);
    item.list_items_ = std::move(items);
    return item;
}

Secs2Item Secs2Item::make_ascii(std::string value) {
    Secs2Item item(ItemFormat::ascii);
    item.ascii_value_ = std::move(value);
    return item;
}

Secs2Item Secs2Item::make_binary(std::vector<std::uint8_t> value) {
    Secs2Item item(ItemFormat::binary);
    item.byte_values_ = std::move(value);
    return item;
}

Secs2Item Secs2Item::make_u1(std::vector<std::uint8_t> value) {
    Secs2Item item(ItemFormat::u1);
    item.byte_values_ = std::move(value);
    return item;
}

Secs2Item Secs2Item::make_u2(std::vector<std::uint16_t> value) {
    Secs2Item item(ItemFormat::u2);
    item.u2_values_ = std::move(value);
    return item;
}

Secs2Item Secs2Item::make_u4(std::vector<std::uint32_t> value) {
    Secs2Item item(ItemFormat::u4);
    item.u4_values_ = std::move(value);
    return item;
}

Secs2Item Secs2Item::make_i4(std::vector<std::int32_t> value) {
    Secs2Item item(ItemFormat::i4);
    item.i4_values_ = std::move(value);
    return item;
}

Secs2Item Secs2Item::make_f8(std::vector<double> value) {
    Secs2Item item(ItemFormat::f8);
    item.f8_values_ = std::move(value);
    return item;
}

ItemFormat Secs2Item::format() const {
    return format_;
}

const std::vector<Secs2Item>& Secs2Item::list_items() const {
    return list_items_;
}

const std::string& Secs2Item::ascii_value() const {
    return ascii_value_;
}

const std::vector<std::uint8_t>& Secs2Item::byte_values() const {
    return byte_values_;
}

const std::vector<std::uint16_t>& Secs2Item::u2_values() const {
    return u2_values_;
}

const std::vector<std::uint32_t>& Secs2Item::u4_values() const {
    return u4_values_;
}

const std::vector<std::int32_t>& Secs2Item::i4_values() const {
    return i4_values_;
}

const std::vector<double>& Secs2Item::f8_values() const {
    return f8_values_;
}

std::string Secs2Item::describe() const {
    std::ostringstream oss;
    switch (format_) {
    case ItemFormat::list:
        oss << "<L[" << list_items_.size() << "]";
        for (const auto& child : list_items_) {
            oss << " " << child.describe();
        }
        oss << ">";
        break;
    case ItemFormat::ascii:
        oss << "<A \"" << ascii_value_ << "\">";
        break;
    case ItemFormat::binary:
        oss << "<B";
        for (std::uint8_t value : byte_values_) {
            oss << " 0x" << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(value);
        }
        oss << ">";
        break;
    case ItemFormat::u1:
        oss << "<U1";
        for (std::uint8_t value : byte_values_) {
            oss << " " << static_cast<int>(value);
        }
        oss << ">";
        break;
    case ItemFormat::u2:
        oss << "<U2";
        for (std::uint16_t value : u2_values_) {
            oss << " " << value;
        }
        oss << ">";
        break;
    case ItemFormat::u4:
        oss << "<U4";
        for (std::uint32_t value : u4_values_) {
            oss << " " << value;
        }
        oss << ">";
        break;
    case ItemFormat::i4:
        oss << "<I4";
        for (std::int32_t value : i4_values_) {
            oss << " " << value;
        }
        oss << ">";
        break;
    case ItemFormat::f8:
        oss << "<F8";
        for (double value : f8_values_) {
            oss << " " << value;
        }
        oss << ">";
        break;
    }
    return oss.str();
}

bool Secs2Item::operator==(const Secs2Item& other) const {
    return format_ == other.format_ &&
           list_items_ == other.list_items_ &&
           ascii_value_ == other.ascii_value_ &&
           byte_values_ == other.byte_values_ &&
           u2_values_ == other.u2_values_ &&
           u4_values_ == other.u4_values_ &&
           i4_values_ == other.i4_values_ &&
           f8_values_ == other.f8_values_;
}

Secs2Item infer_ascii_or_numeric(const std::string& value) {
    try {
        std::size_t processed = 0;
        const auto numeric = std::stoul(value, &processed, 10);
        if (processed == value.size()) {
            return Secs2Item::make_u4({static_cast<std::uint32_t>(numeric)});
        }
    } catch (const std::exception&) {
    }
    return Secs2Item::make_ascii(value);
}

}  // namespace secsgem::secs2
