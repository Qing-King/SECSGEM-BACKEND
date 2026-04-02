#include "secsgem/secs2/secs2_codec.hpp"

#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace secsgem::secs2 {
namespace {

constexpr std::uint8_t kListBase = 0x00U;
constexpr std::uint8_t kBinaryBase = 0x20U;
constexpr std::uint8_t kAsciiBase = 0x40U;
constexpr std::uint8_t kI4Base = 0x70U;
constexpr std::uint8_t kF8Base = 0x80U;
constexpr std::uint8_t kU1Base = 0xA4U;
constexpr std::uint8_t kU2Base = 0xA8U;
constexpr std::uint8_t kU4Base = 0xB0U;

std::uint8_t base_for(ItemFormat format) {
    switch (format) {
    case ItemFormat::list:
        return kListBase;
    case ItemFormat::ascii:
        return kAsciiBase;
    case ItemFormat::binary:
        return kBinaryBase;
    case ItemFormat::u1:
        return kU1Base;
    case ItemFormat::u2:
        return kU2Base;
    case ItemFormat::u4:
        return kU4Base;
    case ItemFormat::i4:
        return kI4Base;
    case ItemFormat::f8:
        return kF8Base;
    }
    throw std::runtime_error("unknown item format");
}

std::size_t byte_length(const Secs2Item& item) {
    switch (item.format()) {
    case ItemFormat::list:
        return item.list_items().size();
    case ItemFormat::ascii:
        return item.ascii_value().size();
    case ItemFormat::binary:
    case ItemFormat::u1:
        return item.byte_values().size();
    case ItemFormat::u2:
        return item.u2_values().size() * sizeof(std::uint16_t);
    case ItemFormat::u4:
        return item.u4_values().size() * sizeof(std::uint32_t);
    case ItemFormat::i4:
        return item.i4_values().size() * sizeof(std::int32_t);
    case ItemFormat::f8:
        return item.f8_values().size() * sizeof(double);
    }
    throw std::runtime_error("unknown item format");
}

std::size_t length_bytes_count(std::size_t length) {
    if (length <= 0xFFU) {
        return 1U;
    }
    if (length <= 0xFFFFU) {
        return 2U;
    }
    if (length <= 0xFFFFFFU) {
        return 3U;
    }
    throw std::runtime_error("SECS-II item too large");
}

void append_length(std::vector<std::uint8_t>& out, std::size_t value, std::size_t bytes) {
    for (std::size_t i = 0; i < bytes; ++i) {
        const auto shift = static_cast<unsigned int>((bytes - i - 1U) * 8U);
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
    }
}

void append_u16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_i32(std::vector<std::uint8_t>& out, std::int32_t value) {
    append_u32(out, static_cast<std::uint32_t>(value));
}

void append_f64(std::vector<std::uint8_t>& out, double value) {
    std::uint64_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value), "unexpected f64 size");
    std::memcpy(&bits, &value, sizeof(bits));
    for (int shift = 56; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>((bits >> shift) & 0xFFU));
    }
}

void encode_item(const Secs2Item& item, std::vector<std::uint8_t>& out) {
    const std::size_t length = byte_length(item);
    const std::size_t lb = length_bytes_count(length);
    out.push_back(static_cast<std::uint8_t>(base_for(item.format()) | lb));
    append_length(out, length, lb);

    switch (item.format()) {
    case ItemFormat::list:
        for (const auto& child : item.list_items()) {
            encode_item(child, out);
        }
        break;
    case ItemFormat::ascii:
        out.insert(out.end(), item.ascii_value().begin(), item.ascii_value().end());
        break;
    case ItemFormat::binary:
    case ItemFormat::u1:
        out.insert(out.end(), item.byte_values().begin(), item.byte_values().end());
        break;
    case ItemFormat::u2:
        for (std::uint16_t value : item.u2_values()) {
            append_u16(out, value);
        }
        break;
    case ItemFormat::u4:
        for (std::uint32_t value : item.u4_values()) {
            append_u32(out, value);
        }
        break;
    case ItemFormat::i4:
        for (std::int32_t value : item.i4_values()) {
            append_i32(out, value);
        }
        break;
    case ItemFormat::f8:
        for (double value : item.f8_values()) {
            append_f64(out, value);
        }
        break;
    }
}

std::size_t read_length(const std::vector<std::uint8_t>& payload, std::size_t offset, std::size_t length_bytes) {
    if (offset + length_bytes > payload.size()) {
        throw std::runtime_error("truncated SECS-II length");
    }
    std::size_t length = 0;
    for (std::size_t i = 0; i < length_bytes; ++i) {
        length = (length << 8U) | payload.at(offset + i);
    }
    return length;
}

std::uint16_t read_u16(const std::vector<std::uint8_t>& payload, std::size_t offset) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(payload.at(offset)) << 8U) |
                                      static_cast<std::uint16_t>(payload.at(offset + 1)));
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& payload, std::size_t offset) {
    return (static_cast<std::uint32_t>(payload.at(offset)) << 24U) |
           (static_cast<std::uint32_t>(payload.at(offset + 1)) << 16U) |
           (static_cast<std::uint32_t>(payload.at(offset + 2)) << 8U) |
           static_cast<std::uint32_t>(payload.at(offset + 3));
}

double read_f64(const std::vector<std::uint8_t>& payload, std::size_t offset) {
    std::uint64_t bits = 0;
    for (std::size_t i = 0; i < 8U; ++i) {
        bits = (bits << 8U) | payload.at(offset + i);
    }
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

Secs2Item decode_item(const std::vector<std::uint8_t>& payload, std::size_t& offset) {
    if (offset >= payload.size()) {
        throw std::runtime_error("missing SECS-II item");
    }

    const std::uint8_t format_byte = payload.at(offset++);
    const std::size_t lb = static_cast<std::size_t>(format_byte & 0x03U);
    if (lb == 0U) {
        throw std::runtime_error("invalid SECS-II length byte count");
    }
    const std::size_t length = read_length(payload, offset, lb);
    offset += lb;
    const std::uint8_t base = static_cast<std::uint8_t>(format_byte & 0xFCU);

    if (base == kListBase) {
        std::vector<Secs2Item> children;
        children.reserve(length);
        for (std::size_t i = 0; i < length; ++i) {
            children.push_back(decode_item(payload, offset));
        }
        return Secs2Item::make_list(std::move(children));
    }

    if (offset + length > payload.size()) {
        throw std::runtime_error("SECS-II payload truncated");
    }

    if (base == kAsciiBase) {
        std::string text(payload.begin() + static_cast<std::ptrdiff_t>(offset),
                         payload.begin() + static_cast<std::ptrdiff_t>(offset + length));
        offset += length;
        return Secs2Item::make_ascii(std::move(text));
    }
    if (base == kBinaryBase) {
        std::vector<std::uint8_t> data(payload.begin() + static_cast<std::ptrdiff_t>(offset),
                                       payload.begin() + static_cast<std::ptrdiff_t>(offset + length));
        offset += length;
        return Secs2Item::make_binary(std::move(data));
    }
    if (base == kU1Base) {
        std::vector<std::uint8_t> data(payload.begin() + static_cast<std::ptrdiff_t>(offset),
                                       payload.begin() + static_cast<std::ptrdiff_t>(offset + length));
        offset += length;
        return Secs2Item::make_u1(std::move(data));
    }
    if (base == kU2Base) {
        if (length % 2U != 0U) {
            throw std::runtime_error("invalid U2 length");
        }
        std::vector<std::uint16_t> data;
        for (std::size_t i = 0; i < length; i += 2U) {
            data.push_back(read_u16(payload, offset + i));
        }
        offset += length;
        return Secs2Item::make_u2(std::move(data));
    }
    if (base == kU4Base) {
        if (length % 4U != 0U) {
            throw std::runtime_error("invalid U4 length");
        }
        std::vector<std::uint32_t> data;
        for (std::size_t i = 0; i < length; i += 4U) {
            data.push_back(read_u32(payload, offset + i));
        }
        offset += length;
        return Secs2Item::make_u4(std::move(data));
    }
    if (base == kI4Base) {
        if (length % 4U != 0U) {
            throw std::runtime_error("invalid I4 length");
        }
        std::vector<std::int32_t> data;
        for (std::size_t i = 0; i < length; i += 4U) {
            data.push_back(static_cast<std::int32_t>(read_u32(payload, offset + i)));
        }
        offset += length;
        return Secs2Item::make_i4(std::move(data));
    }
    if (base == kF8Base) {
        if (length % 8U != 0U) {
            throw std::runtime_error("invalid F8 length");
        }
        std::vector<double> data;
        for (std::size_t i = 0; i < length; i += 8U) {
            data.push_back(read_f64(payload, offset + i));
        }
        offset += length;
        return Secs2Item::make_f8(std::move(data));
    }

    throw std::runtime_error("unsupported SECS-II format byte");
}

}  // namespace

std::vector<std::uint8_t> Secs2Codec::encode(const Secs2Message& message) {
    if (!message.root_item.has_value()) {
        return {};
    }

    std::vector<std::uint8_t> out;
    encode_item(*message.root_item, out);
    return out;
}

Secs2Message Secs2Codec::decode(const std::vector<std::uint8_t>& payload,
                                const secsgem::hsms::HsmsHeader& header) {
    Secs2Message message;
    message.stream = header.stream;
    message.function = header.function;
    message.wbit = header.w_bit;
    message.system_bytes = header.system_bytes;

    if (!payload.empty()) {
        std::size_t offset = 0;
        message.root_item = decode_item(payload, offset);
        if (offset != payload.size()) {
            throw std::runtime_error("unexpected trailing bytes in SECS-II payload");
        }
    }
    return message;
}

std::string Secs2Message::describe() const {
    std::ostringstream oss;
    oss << "S" << static_cast<int>(stream) << "F" << static_cast<int>(function);
    if (wbit) {
        oss << " W";
    }
    oss << " SB=0x" << std::hex << std::uppercase << system_bytes;
    if (root_item.has_value()) {
        oss << " " << root_item->describe();
    }
    return oss.str();
}

}  // namespace secsgem::secs2
