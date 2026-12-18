// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only view of a Tomodachi Life: Living the Dream .sav container.
// Format facts: docs/REVERSE_ENGINEERING.md. Every read is bounds-checked; a field that is
// absent or malformed is std::nullopt, never a zero that could pass for real data.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tlc {

// MurmurHash3 x86_32, seed 0: the game's key for every field name and enum value.
constexpr std::uint32_t Murmur3(std::string_view s) {
    const auto rotl = [](std::uint32_t x, int r) { return (x << r) | (x >> (32 - r)); };
    const auto byte = [&](std::size_t i) { return std::uint32_t(static_cast<unsigned char>(s[i])); };
    const auto mix = [&](std::uint32_t k) { return rotl(k * 0xcc9e2d51u, 15) * 0x1b873593u; };
    std::uint32_t h = 0;
    std::size_t i = 0;
    for (; i + 4 <= s.size(); i += 4) {
        h ^= mix(byte(i) | byte(i + 1) << 8 | byte(i + 2) << 16 | byte(i + 3) << 24);
        h = rotl(h, 13) * 5 + 0xe6546b64u;
    }
    std::uint32_t tail = 0;
    for (std::size_t j = i; j < s.size(); ++j)
        tail |= byte(j) << (8 * (j - i));
    if (i < s.size())
        h ^= mix(tail);
    h ^= std::uint32_t(s.size());
    h = (h ^ (h >> 16)) * 0x85ebca6bu;
    h = (h ^ (h >> 13)) * 0xc2b2ae35u;
    return h ^ (h >> 16);
}

// Codes measured on real saves against GameDataList: each code maps to a single GameDataList type.
enum class FieldType : std::uint32_t {
    Bool = 0, // value in the slot
    BoolArray = 1,
    Int = 2,
    IntArray = 3,
    Float = 4,
    FloatArray = 5,
    Enum = 6,
    EnumArray = 7,
    Binary = 18,      // u32 size, then the bytes
    BinaryArray = 19, // u32 count, then per element u32 size + bytes (size 0 = empty element)
    UInt = 20,
    UIntArray = 21,
    Int64 = 22,       // 64-bit scalars live in the heap, not in the slot
    Int64Array = 23,
    UInt64 = 24,
    UInt64Array = 25,
    WString16 = 0x1a,
    WString16Array = 0x1b,
    WString32 = 0x1c,
    WString32Array = 0x1d,
    WString64 = 0x1e,
    WString64Array = 0x1f,
};

class SaveContainer {
public:
    static std::optional<SaveContainer> Parse(std::vector<std::uint8_t> bytes);

    std::size_t FieldCount() const { return fields_.size(); }
    std::optional<std::int32_t> Int(std::string_view name) const;
    std::optional<std::uint32_t> UInt(std::string_view name) const;
    // Int/UInt/Enum arrays share one 32-bit layout.
    std::optional<std::vector<std::uint32_t>> Words(std::string_view name) const;
    std::optional<std::vector<bool>> Flags(std::string_view name) const; // bit-packed
    std::optional<bool> Bool(std::string_view name) const;
    std::optional<std::int64_t> Int64(std::string_view name) const;
    std::optional<std::uint64_t> UInt64(std::string_view name) const;
    // Int64/UInt64 arrays share one 64-bit layout.
    std::optional<std::vector<std::uint64_t>> Words64(std::string_view name) const;
    std::optional<std::vector<float>> Floats(std::string_view name) const;
    std::optional<std::vector<std::uint8_t>> Blob(std::string_view name) const;
    // An empty element is an empty vector: the game keeps size 0 for an unused slot.
    std::optional<std::vector<std::vector<std::uint8_t>>> Blobs(std::string_view name) const;
    std::optional<std::string> Text(std::string_view name) const; // UTF-8
    std::optional<std::vector<std::string>> Texts(std::string_view name) const;

private:
    struct Field {
        FieldType type;
        std::uint32_t slot;
    };
    const Field* Find(std::string_view name) const;
    std::optional<std::uint32_t> U32(std::size_t at) const;
    std::optional<std::uint64_t> U64(std::size_t at) const;
    std::optional<std::string> Utf16(std::size_t at, std::size_t units) const;

    std::vector<std::uint8_t> bytes_;
    std::unordered_map<std::uint32_t, Field> fields_;
};

} // namespace tlc
