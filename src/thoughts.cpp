// SPDX-License-Identifier: GPL-3.0-or-later
#include "thoughts.h"

#include <algorithm>
#include <charconv>

#include "byml.h"
#include "save_container.h"

namespace tlc::thoughts {

std::optional<Table> Load(const CatalogReader& read) {
    const auto bytes = ReadTable(read, "TroubleParam");
    const auto doc = bytes ? Byml::Parse(*bytes) : std::nullopt;
    if (!doc || doc->Root().kind() != Byml::Kind::Array)
        return std::nullopt;
    Table out;
    const auto root = doc->Root();
    for (std::size_t i = 0; i < root.Size(); ++i) {
        const auto row = root.At(i);
        const auto name = row.Get("Name").String();
        const auto balloon = row.Get("BalloonType").Integer();
        if (name && !name->empty() && balloon && *balloon >= 0 && *balloon <= INT64_C(0xFFFFFFFF))
            out.emplace(Murmur3(*name), std::uint32_t(*balloon));
    }
    return out.empty() ? std::nullopt : std::optional{std::move(out)};
}

std::optional<Kind> KindOf(const Resident& r, const Table* table, std::int64_t now) {
    if (!r.trouble || *r.trouble == 0)
        return std::nullopt;
    if (r.trouble_end && *r.trouble_end != 0 && (now < 0 || std::uint64_t(now) >= *r.trouble_end))
        return std::nullopt;
    const auto row = table ? table->find(*r.trouble) : Table::const_iterator{};
    if (!table || row == table->end())
        return Kind::Unknown;
    switch (row->second) {
    case Murmur3("None"):
        return std::nullopt; // the game shows nothing
    case Murmur3("Normal"):
        return Kind::Normal;
    case Murmur3("Relation"):
        return Kind::Relation;
    case Murmur3("Depress"):
        return Kind::Depress;
    case Murmur3("Love"):
        return Kind::Love;
    case Murmur3("Fight"):
        return Kind::Fight;
    default:
        return Kind::Unknown;
    }
}

std::optional<Shown> Bubble::Step(std::optional<Kind> kind, std::int64_t frame) {
    if (!known_) {
        known_ = true;
        kind_ = kind;
        from_ = frame - motion::Last(InScale);
    }
    auto age = [&] { return int(std::clamp<std::int64_t>(frame - from_, 0, 1000)); };
    if (leaving_ && age() >= motion::Last(Out)) {
        leaving_ = false;
        kind_.reset();
    }
    if (!leaving_ && kind_ != kind) {
        from_ = frame;
        if (kind_)
            leaving_ = true;
        else
            kind_ = kind;
    }
    if (!kind_)
        return std::nullopt;
    if (leaving_)
        return Shown{*kind_, motion::At(Out, age()), 1000};
    return Shown{*kind_, motion::At(In, age()), motion::At(InScale, age())};
}

std::string KeyOf(Kind kind, int drawing, int side) {
    return MarkKey + std::to_string(int(kind)) + ':' + std::to_string(drawing) + ':' + std::to_string(side);
}

std::optional<Wanted> ReadKey(std::string_view key) {
    if (!key.starts_with(MarkKey))
        return std::nullopt;
    const char* at = key.data() + std::string_view{MarkKey}.size();
    const char* const end = key.data() + key.size();
    int v[3]{};
    for (int i = 0; i < 3; ++i) {
        const auto [next, error] = std::from_chars(at, end, v[i]);
        if (error != std::errc{} || (i < 2 ? next == end || *next != ':' : next != end))
            return std::nullopt;
        at = next + (i < 2);
    }
    if (v[0] < 0 || v[0] > int(Kind::Fight) || v[1] < 0 || v[1] >= Drawings || v[2] < 8 || v[2] > 256)
        return std::nullopt;
    return Wanted{Kind(v[0]), v[1], v[2]};
}

} // namespace tlc::thoughts
