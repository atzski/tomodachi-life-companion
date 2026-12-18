// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only view of a BYML document, the format of the game's data tables (RSDB/*.rstbl.byml).
// Written from the public description of the format (https://zeldamods.org/wiki/BYML), versions
// 2 to 7, either byte order ("YB" little-endian, "BY" big-endian). Nothing is copied: the bytes
// must outlive every node. Each offset is checked when it is followed, and a chain of containers
// stops at MaxDepth, so a damaged or hostile file gives Invalid nodes, never a read out of bounds.
// A value that is absent or of another type is std::nullopt, never a default.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "game_files.h"

namespace tlc {

class Byml {
public:
    enum class Kind : std::uint8_t {
        Invalid, // missing, out of bounds or too deep
        Other,   // a node type this reader does not decode (binary data, hash tables)
        Null, String, Array, Dictionary, Bool, Int, Float, UInt, Int64, UInt64, Double,
    };
    static constexpr int MaxDepth = 32;

    class Node {
    public:
        Node() = default;
        Kind kind() const;
        bool Valid() const { return kind() != Kind::Invalid; }

        // Array and dictionary: number of items; 0 for anything else.
        std::size_t Size() const;
        // Array item, or dictionary value in key order; Invalid out of range.
        Node At(std::size_t i) const;
        // Dictionary only: the key of item i.
        std::optional<std::string_view> KeyAt(std::size_t i) const;
        // Dictionary only: the value under `key`; Invalid when there is none.
        Node Get(std::string_view key) const;

        std::optional<std::string_view> String() const;
        std::optional<bool> Bool() const;
        std::optional<float> Float() const;
        std::optional<double> Double() const;
        std::optional<std::int32_t> Int() const;
        std::optional<std::uint32_t> UInt() const;
        std::optional<std::int64_t> Int64() const;
        std::optional<std::uint64_t> UInt64() const;
        // Any integer type, when its value fits in 64 signed bits.
        std::optional<std::int64_t> Integer() const;

    private:
        friend class Byml;
        const Byml* doc_ = nullptr;
        std::uint8_t type_ = 0;
        std::uint32_t value_ = 0;
        int depth_ = 0;
    };

    // nullopt when the header is not a BYML header of versions 2-7 or points outside the bytes.
    static std::optional<Byml> Parse(ByteView bytes);

    // Nodes keep a pointer to this object: do not move or destroy it while they are used.
    Byml(const Byml&) = delete;
    Byml& operator=(const Byml&) = delete;
    Byml(Byml&&) = default;
    Byml& operator=(Byml&&) = default;

    Node Root() const;
    bool BigEndian() const { return big_; }
    std::uint16_t Version() const { return version_; }

private:
    Byml() = default;
    std::uint32_t U32(std::uint64_t at) const; // 0 out of bounds; callers check bounds first
    std::uint32_t U24(std::uint64_t at) const;
    bool Fits(std::uint64_t at, std::uint64_t n) const { return at <= bytes_.size() && n <= bytes_.size() - at; }
    std::optional<std::string_view> TableString(std::uint32_t table, std::uint32_t index) const;
    std::optional<std::uint64_t> Wide(std::uint32_t at) const;
    Node Make(std::uint8_t type, std::uint32_t value, int depth) const;
    std::uint32_t Count(const Node& n) const; // items of a container node, 0 when it does not fit
    std::optional<std::uint32_t> KeyIndex(std::string_view key) const;

    ByteView bytes_;
    bool big_ = false;
    std::uint16_t version_ = 0;
    std::uint32_t keys_ = 0, strings_ = 0, root_ = 0; // node offsets, 0 = none
};

} // namespace tlc
