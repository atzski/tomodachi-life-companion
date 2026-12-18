// SPDX-License-Identifier: GPL-3.0-or-later
#include "save_container.h"

#include <bit>
#include <cstdint>

namespace tlc {
namespace {
constexpr std::uint32_t Magic = 0x01020304;
constexpr std::size_t TableStart = 0x20;

// Characters per string for a WString type (scalar or array); 0 = not a string type.
std::size_t StringUnits(FieldType scalar) {
    switch (scalar) {
    case FieldType::WString16:
        return 16;
    case FieldType::WString32:
        return 32;
    case FieldType::WString64:
        return 64;
    default:
        return 0;
    }
}

void AppendUtf8(std::string& out, std::uint32_t c) {
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xc0 | c >> 6);
        out += char(0x80 | (c & 0x3f));
    } else if (c < 0x10000) {
        out += char(0xe0 | c >> 12);
        out += char(0x80 | (c >> 6 & 0x3f));
        out += char(0x80 | (c & 0x3f));
    } else {
        out += char(0xf0 | c >> 18);
        out += char(0x80 | (c >> 12 & 0x3f));
        out += char(0x80 | (c >> 6 & 0x3f));
        out += char(0x80 | (c & 0x3f));
    }
}
} // namespace

std::optional<std::uint32_t> SaveContainer::U32(std::size_t at) const {
    if (at > bytes_.size() || bytes_.size() - at < 4)
        return std::nullopt;
    const auto* p = bytes_.data() + at;
    return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 |
           std::uint32_t(p[3]) << 24;
}

std::optional<SaveContainer> SaveContainer::Parse(std::vector<std::uint8_t> bytes) {
    SaveContainer save;
    save.bytes_ = std::move(bytes);
    const auto magic = save.U32(0);
    const auto heap = save.U32(8);
    if (!magic || *magic != Magic || !heap || *heap < TableStart || *heap > save.bytes_.size() ||
        (*heap - TableStart) % 8 != 0) {
        return std::nullopt;
    }
    std::uint32_t type = 0;
    for (std::size_t at = TableStart; at < *heap; at += 8) {
        const std::uint32_t hash = *save.U32(at);
        const std::uint32_t slot = *save.U32(at + 4);
        if (hash == 0)
            type = slot; // sentinel: the entries that follow have this type
        else
            save.fields_.insert_or_assign(hash, Field{FieldType(type), slot});
    }
    if (save.fields_.empty())
        return std::nullopt;
    return save;
}

const SaveContainer::Field* SaveContainer::Find(std::string_view name) const {
    const auto it = fields_.find(Murmur3(name));
    return it == fields_.end() ? nullptr : &it->second;
}

std::optional<std::int32_t> SaveContainer::Int(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::Int)
        return std::nullopt;
    return std::int32_t(f->slot);
}

std::optional<std::uint32_t> SaveContainer::UInt(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || (f->type != FieldType::UInt && f->type != FieldType::Enum))
        return std::nullopt;
    return f->slot;
}

std::optional<std::vector<std::uint32_t>> SaveContainer::Words(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || (f->type != FieldType::IntArray && f->type != FieldType::UIntArray &&
               f->type != FieldType::EnumArray)) {
        return std::nullopt;
    }
    const auto count = U32(f->slot);
    const std::size_t first = std::size_t(f->slot) + 4;
    if (!count || *count > (bytes_.size() - first) / 4)
        return std::nullopt;
    std::vector<std::uint32_t> out(*count);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = *U32(first + i * 4);
    return out;
}

std::optional<std::vector<bool>> SaveContainer::Flags(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::BoolArray)
        return std::nullopt;
    const auto count = U32(f->slot);
    const std::size_t first = std::size_t(f->slot) + 4;
    if (!count || *count > (bytes_.size() - first) * 8)
        return std::nullopt;
    std::vector<bool> out(*count);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = (bytes_[first + i / 8] >> (i % 8) & 1) != 0;
    return out;
}

std::optional<std::uint64_t> SaveContainer::U64(std::size_t at) const {
    const auto lo = U32(at);
    const auto hi = at <= SIZE_MAX - 4 ? U32(at + 4) : std::nullopt;
    if (!lo || !hi)
        return std::nullopt;
    return std::uint64_t(*hi) << 32 | *lo;
}

std::optional<bool> SaveContainer::Bool(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::Bool || f->slot > 1)
        return std::nullopt;
    return f->slot != 0;
}

std::optional<std::int64_t> SaveContainer::Int64(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::Int64)
        return std::nullopt;
    const auto v = U64(f->slot);
    return v ? std::optional{std::int64_t(*v)} : std::nullopt;
}

std::optional<std::uint64_t> SaveContainer::UInt64(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::UInt64)
        return std::nullopt;
    return U64(f->slot);
}

std::optional<std::vector<std::uint64_t>> SaveContainer::Words64(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || (f->type != FieldType::Int64Array && f->type != FieldType::UInt64Array))
        return std::nullopt;
    const auto count = U32(f->slot);
    const std::size_t first = std::size_t(f->slot) + 4;
    if (!count || *count > (bytes_.size() - first) / 8)
        return std::nullopt;
    std::vector<std::uint64_t> out(*count);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = *U64(first + i * 8);
    return out;
}

std::optional<std::vector<float>> SaveContainer::Floats(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::FloatArray)
        return std::nullopt;
    const auto count = U32(f->slot);
    const std::size_t first = std::size_t(f->slot) + 4;
    if (!count || *count > (bytes_.size() - first) / 4)
        return std::nullopt;
    std::vector<float> out(*count);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = std::bit_cast<float>(*U32(first + i * 4));
    return out;
}

std::optional<std::vector<std::uint8_t>> SaveContainer::Blob(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::Binary)
        return std::nullopt;
    const auto size = U32(f->slot);
    const std::size_t first = std::size_t(f->slot) + 4;
    if (!size || *size > bytes_.size() - first)
        return std::nullopt;
    return std::vector<std::uint8_t>(bytes_.begin() + first, bytes_.begin() + first + *size);
}

std::optional<std::vector<std::vector<std::uint8_t>>> SaveContainer::Blobs(std::string_view name) const {
    const auto* f = Find(name);
    if (!f || f->type != FieldType::BinaryArray)
        return std::nullopt;
    const auto count = U32(f->slot);
    std::size_t at = std::size_t(f->slot) + 4;
    // Every element has at least its 4-byte size: a larger count cannot be real.
    if (!count || *count > (bytes_.size() - at) / 4)
        return std::nullopt;
    std::vector<std::vector<std::uint8_t>> out(*count);
    for (auto& element : out) {
        const auto size = U32(at);
        if (!size || *size > bytes_.size() - at - 4)
            return std::nullopt;
        element.assign(bytes_.begin() + at + 4, bytes_.begin() + at + 4 + *size);
        at += 4 + std::size_t(*size);
    }
    return out;
}

std::optional<std::string> SaveContainer::Utf16(std::size_t at, std::size_t units) const {
    if (at > bytes_.size() || bytes_.size() - at < units * 2)
        return std::nullopt;
    const auto unit = [&](std::size_t i) {
        return std::uint32_t(bytes_[at + i * 2] | bytes_[at + i * 2 + 1] << 8);
    };
    std::string out;
    for (std::size_t i = 0; i < units; ++i) {
        std::uint32_t c = unit(i);
        if (c == 0)
            break;
        if (c >= 0xd800 && c < 0xe000) {
            const std::uint32_t low = i + 1 < units ? unit(i + 1) : 0;
            if (c < 0xdc00 && low >= 0xdc00 && low < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
                ++i;
            } else {
                c = 0xfffd;
            }
        }
        AppendUtf8(out, c);
    }
    return out;
}

std::optional<std::string> SaveContainer::Text(std::string_view name) const {
    const auto* f = Find(name);
    const std::size_t units = f ? StringUnits(f->type) : 0;
    return units ? Utf16(f->slot, units) : std::nullopt;
}

std::optional<std::vector<std::string>> SaveContainer::Texts(std::string_view name) const {
    const auto* f = Find(name);
    const std::size_t units = f ? StringUnits(FieldType(std::uint32_t(f->type) - 1)) : 0;
    if (!units)
        return std::nullopt;
    const auto count = U32(f->slot);
    const std::size_t first = std::size_t(f->slot) + 4;
    if (!count || *count > (bytes_.size() - first) / (units * 2))
        return std::nullopt;
    std::vector<std::string> out;
    out.reserve(*count);
    for (std::size_t i = 0; i < *count; ++i)
        out.push_back(*Utf16(first + i * units * 2, units));
    return out;
}

} // namespace tlc
