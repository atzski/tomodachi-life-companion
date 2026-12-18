// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_data.h"

#include <functional>
#include <string>
#include <string_view>

#include "byml.h"
#include "save_container.h" // Murmur3
#include "zstd_decode.h"

namespace tlc {
namespace {

constexpr std::size_t MaxFile = std::size_t{64} << 20;
constexpr std::int64_t Hidden = 99'999'999;

// "Work/Component/MapObjectListUI/ObjBenchPark.actor__...gyml" -> "ObjBenchPark".
std::string_view Stem(std::string_view path) {
    path.remove_prefix(path.rfind('/') + 1); // npos + 1 is 0
    return path.substr(0, path.find('.'));
}
// Every row of a table of the base game: the catalogue knows how to follow an update, these did not move.
bool Rows(const CatalogReader& read, const char* table, const std::function<void(std::uint32_t, const Byml::Node&)>& each) {
    const std::string path = std::string("RSDB/") + table + ".Product.100.rstbl.byml.zs";
    auto packed = read(path);
    if (!packed)
        packed = read("base:" + path);
    const auto bytes = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
    const auto doc = bytes ? Byml::Parse(*bytes) : std::nullopt;
    if (!doc || doc->Root().Size() == 0)
        return false;
    for (std::size_t i = 0; i < doc->Root().Size(); ++i) {
        const auto row = doc->Root().At(i);
        if (const auto name = row.Get("__RowId").String())
            each(Murmur3(Stem(*name)), row);
    }
    return true;
}

} // namespace

std::optional<BuildData> BuildData::Load(const CatalogReader& read, const Catalog& catalog) {
    // The words behind two of the numbers were not found: what their rows hold says what they are (the fences,
    // steps and guardrails; the benches, lamps and games).
    constexpr std::uint32_t Facility = Murmur3("Facility"), Plant = Murmur3("Plant"), Fences = 186972261, Objects = 3349149161;
    std::unordered_map<std::uint32_t, bool> facility;
    Rows(read, "MapObjectMisc", [&](std::uint32_t key, const Byml::Node& row) {
        facility[key] = row.Get("EditCategory").Integer() == std::int64_t(Facility);
    });
    BuildData rows;
    const bool got = Rows(read, "MapObjectListUI", [&](std::uint32_t key, const Byml::Node& row) {
        const auto sort = row.Get("ListSort").Integer(), tab = row.Get("ShopTabCategory").Integer();
        if (!sort || *sort < 0 || *sort >= Hidden || !tab)
            return;
        const auto at = facility.find(key);
        const auto shelf = std::uint32_t(*tab) == Objects  ? std::optional{EditShelf::Object}
                           : std::uint32_t(*tab) == Fences ? std::optional{EditShelf::Fence}
                           : std::uint32_t(*tab) == Plant  ? std::optional{EditShelf::Plant}
                           : at != facility.end() && at->second ? std::optional{EditShelf::Facility}
                                                                : std::nullopt; // a floor
        if (shelf)
            rows.places[key] = {*shelf, int(*sort)};
    });
    if (!got)
        return std::nullopt;
    BuildData out;
    for (const auto& item : catalog.Items()) {
        if (item.shelf != Shelf::MapObject)
            continue;
        auto at = rows.places.find(item.hash);
        if (at == rows.places.end() && item.parent)
            at = rows.places.find(*item.parent);
        if (at != rows.places.end())
            out.places.emplace(item.hash, at->second);
    }
    return out;
}

} // namespace tlc
