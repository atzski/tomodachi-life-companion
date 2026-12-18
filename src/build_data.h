// SPDX-License-Identifier: GPL-3.0-or-later
// What the building page reads in the game's tables: in which category of the editor's drawer a thing is, and
// after which other one. No dependency on Eden. Slow: asset worker only.
//
// MapObjectListUI (RSDB) has one row per thing: ShopTabCategory, its category (buildings have "Invalid" there and
// "Facility" in MapObjectMisc.EditCategory), and ListSort, which no two things of a category share but two
// flowers (541) and three buildings (144); 99999999: never listed. Proven by captures: plants 501 before 515,
// buildings 22 before 23. Not proven: the rest of each list, and whether the colours of a thing are side by side.
// So the order only says which way to go and how far; the name the game writes says where it is (build_hand.h).
#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

#include "build_sight.h" // EditShelf
#include "catalog.h"

namespace tlc {

struct DrawerPlace {
    EditShelf shelf = EditShelf::Object;
    int sort = 0; // ListSort
};
struct BuildData {
    std::unordered_map<std::uint32_t, DrawerPlace> places; // by actor, a colour being at the place of what it varies

    // nullopt: the table of the list cannot be read.
    static std::optional<BuildData> Load(const CatalogReader& read, const Catalog& catalog);
};

} // namespace tlc
