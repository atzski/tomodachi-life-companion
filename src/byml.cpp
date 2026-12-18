// SPDX-License-Identifier: GPL-3.0-or-later
#include "byml.h"

#include <bit>
#include <cstring>
#include <limits>

namespace tlc {
namespace {

// Node types, from the public description of the format.
constexpr std::uint8_t TypeString = 0xA0, TypeBinary = 0xA1, TypeAlignedBinary = 0xA2;
constexpr std::uint8_t TypeArray = 0xC0, TypeDictionary = 0xC1, TypeStringTable = 0xC2;
constexpr std::uint8_t TypeHashTable = 0x20, TypeRemappedHashTable = 0x21;
constexpr std::uint8_t TypeBool = 0xD0, TypeInt = 0xD1, TypeFloat = 0xD2, TypeUInt = 0xD3;
constexpr std::uint8_t TypeInt64 = 0xD4, TypeUInt64 = 0xD5, TypeDouble = 0xD6, TypeNull = 0xFF;

constexpr std::uint64_t Align4(std::uint64_t n) {
    return (n + 3) & ~std::uint64_t(3);
}

} // namespace

std::optional<Byml> Byml::Parse(ByteView bytes) {
    if (bytes.size() < 16)
        return std::nullopt;
    Byml doc;
    doc.bytes_ = bytes;
    if (bytes[0] == 'B' && bytes[1] == 'Y')
        doc.big_ = true;
    else if (!(bytes[0] == 'Y' && bytes[1] == 'B'))
        return std::nullopt;
    doc.version_ = std::uint16_t(doc.big_ ? bytes[2] << 8 | bytes[3] : bytes[3] << 8 | bytes[2]);
    if (doc.version_ < 2 || doc.version_ > 7)
        return std::nullopt;
    doc.keys_ = doc.U32(4);
    doc.strings_ = doc.U32(8);
    doc.root_ = doc.U32(12);
    for (const auto table : {doc.keys_, doc.strings_}) {
        if (table != 0 && (table < 16 || !doc.Fits(table, 4) || bytes[table] != TypeStringTable))
            return std::nullopt;
    }
    if (doc.root_ != 0) {
        if (doc.root_ < 16 || !doc.Fits(doc.root_, 4))
            return std::nullopt;
        const auto type = bytes[doc.root_];
        if (type != TypeArray && type != TypeDictionary && type != TypeHashTable && type != TypeRemappedHashTable)
            return std::nullopt;
    }
    return doc;
}

std::uint32_t Byml::U32(std::uint64_t at) const {
    if (!Fits(at, 4))
        return 0;
    const auto* p = bytes_.data() + at;
    return big_ ? std::uint32_t(p[0]) << 24 | std::uint32_t(p[1]) << 16 | std::uint32_t(p[2]) << 8 | p[3]
                : std::uint32_t(p[3]) << 24 | std::uint32_t(p[2]) << 16 | std::uint32_t(p[1]) << 8 | p[0];
}

std::uint32_t Byml::U24(std::uint64_t at) const {
    if (!Fits(at, 3))
        return 0;
    const auto* p = bytes_.data() + at;
    return big_ ? std::uint32_t(p[0]) << 16 | std::uint32_t(p[1]) << 8 | p[2]
                : std::uint32_t(p[2]) << 16 | std::uint32_t(p[1]) << 8 | p[0];
}

std::optional<std::uint64_t> Byml::Wide(std::uint32_t at) const {
    if (!Fits(at, 8))
        return std::nullopt;
    const std::uint64_t a = U32(at), b = U32(std::uint64_t(at) + 4);
    return big_ ? a << 32 | b : b << 32 | a;
}

// Offsets in a string table count from the table itself; each string ends with a zero byte.
std::optional<std::string_view> Byml::TableString(std::uint32_t table, std::uint32_t index) const {
    if (table == 0 || index >= U24(std::uint64_t(table) + 1) || !Fits(table, 8 + 4ull * index))
        return std::nullopt;
    const std::uint64_t at = std::uint64_t(table) + U32(std::uint64_t(table) + 4 + 4ull * index);
    if (at >= bytes_.size())
        return std::nullopt;
    const auto* start = bytes_.data() + at;
    const void* end = std::memchr(start, 0, bytes_.size() - std::size_t(at));
    if (!end)
        return std::nullopt;
    const auto length = std::size_t(static_cast<const std::uint8_t*>(end) - start);
    return std::string_view(reinterpret_cast<const char*>(start), length);
}

std::uint32_t Byml::Count(const Node& n) const {
    const std::uint32_t count = U24(std::uint64_t(n.value_) + 1);
    const std::uint64_t size = n.type_ == TypeArray ? 4 + Align4(count) + 4ull * count : 4 + 8ull * count;
    return Fits(n.value_, size) ? count : 0;
}

Byml::Node Byml::Make(std::uint8_t type, std::uint32_t value, int depth) const {
    Node n;
    if (depth > MaxDepth)
        return n;
    switch (type) {
    case TypeArray:
    case TypeDictionary:
        // A container is a node of its own: its first byte repeats its type.
        if (!Fits(value, 4) || bytes_[value] != type)
            return n;
        break;
    case TypeInt64:
    case TypeUInt64:
    case TypeDouble:
        if (!Fits(value, 8))
            return n;
        break;
    case TypeString:
    case TypeBool:
    case TypeInt:
    case TypeFloat:
    case TypeUInt:
    case TypeNull:
    case TypeBinary:
    case TypeAlignedBinary:
    case TypeHashTable:
    case TypeRemappedHashTable:
        break;
    default:
        return n;
    }
    n.doc_ = this;
    n.type_ = type;
    n.value_ = value;
    n.depth_ = depth;
    return n;
}

std::optional<std::uint32_t> Byml::KeyIndex(std::string_view key) const {
    // The key table is sorted; an unsorted one only makes keys unfindable.
    std::uint32_t low = 0, high = U24(std::uint64_t(keys_) + 1);
    while (keys_ != 0 && low < high) {
        const std::uint32_t mid = low + (high - low) / 2;
        const auto at = TableString(keys_, mid);
        if (!at)
            return std::nullopt;
        if (*at == key)
            return mid;
        if (*at < key)
            low = mid + 1;
        else
            high = mid;
    }
    return std::nullopt;
}

Byml::Node Byml::Root() const {
    if (root_ == 0) {
        Node n;
        n.doc_ = this;
        n.type_ = TypeNull;
        return n;
    }
    return Make(bytes_[root_], root_, 0);
}

Byml::Kind Byml::Node::kind() const {
    if (!doc_)
        return Kind::Invalid;
    switch (type_) {
    case TypeString: return Kind::String;
    case TypeArray: return Kind::Array;
    case TypeDictionary: return Kind::Dictionary;
    case TypeBool: return Kind::Bool;
    case TypeInt: return Kind::Int;
    case TypeFloat: return Kind::Float;
    case TypeUInt: return Kind::UInt;
    case TypeInt64: return Kind::Int64;
    case TypeUInt64: return Kind::UInt64;
    case TypeDouble: return Kind::Double;
    case TypeNull: return Kind::Null;
    default: return Kind::Other;
    }
}

std::size_t Byml::Node::Size() const {
    if (!doc_ || (type_ != TypeArray && type_ != TypeDictionary))
        return 0;
    return doc_->Count(*this);
}

Byml::Node Byml::Node::At(std::size_t i) const {
    if (i >= Size())
        return {};
    const std::uint64_t at = value_;
    if (type_ == TypeArray) {
        const std::uint32_t count = doc_->Count(*this);
        const std::uint8_t type = doc_->bytes_[std::size_t(at + 4 + i)];
        return doc_->Make(type, doc_->U32(at + 4 + Align4(count) + 4ull * i), depth_ + 1);
    }
    const std::uint64_t entry = at + 4 + 8ull * i;
    return doc_->Make(doc_->bytes_[std::size_t(entry + 3)], doc_->U32(entry + 4), depth_ + 1);
}

std::optional<std::string_view> Byml::Node::KeyAt(std::size_t i) const {
    if (type_ != TypeDictionary || i >= Size())
        return std::nullopt;
    return doc_->TableString(doc_->keys_, doc_->U24(std::uint64_t(value_) + 4 + 8ull * i));
}

Byml::Node Byml::Node::Get(std::string_view key) const {
    if (type_ != TypeDictionary || !doc_)
        return {};
    const auto index = doc_->KeyIndex(key);
    if (!index)
        return {};
    for (std::size_t i = 0, n = Size(); i < n; ++i) {
        if (doc_->U24(std::uint64_t(value_) + 4 + 8ull * i) == *index)
            return At(i);
    }
    return {};
}

std::optional<std::string_view> Byml::Node::String() const {
    if (!doc_ || type_ != TypeString)
        return std::nullopt;
    return doc_->TableString(doc_->strings_, value_);
}

std::optional<bool> Byml::Node::Bool() const {
    return doc_ && type_ == TypeBool ? std::optional{value_ != 0} : std::nullopt;
}

std::optional<float> Byml::Node::Float() const {
    return doc_ && type_ == TypeFloat ? std::optional{std::bit_cast<float>(value_)} : std::nullopt;
}

std::optional<std::int32_t> Byml::Node::Int() const {
    return doc_ && type_ == TypeInt ? std::optional{std::bit_cast<std::int32_t>(value_)} : std::nullopt;
}

std::optional<std::uint32_t> Byml::Node::UInt() const {
    return doc_ && type_ == TypeUInt ? std::optional{value_} : std::nullopt;
}

std::optional<std::int64_t> Byml::Node::Int64() const {
    if (!doc_ || type_ != TypeInt64)
        return std::nullopt;
    const auto v = doc_->Wide(value_);
    return v ? std::optional{std::bit_cast<std::int64_t>(*v)} : std::nullopt;
}

std::optional<std::uint64_t> Byml::Node::UInt64() const {
    return doc_ && type_ == TypeUInt64 ? doc_->Wide(value_) : std::nullopt;
}

std::optional<double> Byml::Node::Double() const {
    if (!doc_ || type_ != TypeDouble)
        return std::nullopt;
    const auto v = doc_->Wide(value_);
    return v ? std::optional{std::bit_cast<double>(*v)} : std::nullopt;
}

std::optional<std::int64_t> Byml::Node::Integer() const {
    if (const auto v = Int())
        return *v;
    if (const auto v = UInt())
        return *v;
    if (const auto v = Int64())
        return *v;
    if (const auto v = UInt64(); v && *v <= std::uint64_t(std::numeric_limits<std::int64_t>::max()))
        return std::int64_t(*v);
    return std::nullopt;
}

} // namespace tlc
