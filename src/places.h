// SPDX-License-Identifier: GPL-3.0-or-later
// What is under a tap on the island's map: a resident's house first (ResidentAt), else an object
// placed on the island, found with the cells the game's tables give it (CatalogItem::footprint,
// ActorOnGridRegionSetting). And what the card of that object shows: the game's own name,
// description (MapObject*_Caption) and icon. No dependency on Eden. One pass over the placed
// objects: fast enough for a tap, never at every sample.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "catalog.h"
#include "island.h"

namespace tlc {

// The footprint of an actor (CatalogItem::footprint order: bit (dy + 1) * 3 + (dx + 1), north is
// dy = -1); nullopt when the game's tables do not know the actor, which then has no card.
using FootprintOf = std::function<std::optional<std::uint16_t>(std::uint32_t actor)>;

// The cells taken around an object turned by `rot_y` (degrees). 180 turns the footprint around
// its centre. The direction of a quarter turn is not proven: 90 and 270 take the cells of both
// quarter turns, an unknown turn those of all four (our choice: a tap a cell too wide rather than
// missed).
std::uint16_t TurnedFootprint(std::uint16_t footprint, std::optional<std::int32_t> rot_y);

// Index in island.placed of the object whose cells hold (x, y), in cells, nullopt when none. When
// several do, the one whose centre is nearest, then the first. Weeds are left out: the map does
// not draw them.
std::optional<std::size_t> ObjectAt(const Island& island, const FootprintOf& footprint, float x, float y);
std::optional<std::size_t> ObjectAt(const Island& island, const Catalog& catalog, float x, float y);

// A tap on the map: the resident of a house (or of its marker), else a placed object.
struct MapHit {
    std::optional<std::size_t> resident; // index in island.residents
    std::optional<std::size_t> object;   // index in island.placed, only when no resident
};
// When nothing is right under it, the house or the object whose cells are nearest, up to `tolerance`
// cells from the tap; as near, the one whose centre is nearest, then the house. Without the game's
// tables nothing is guessed: the thing really tapped may be one they alone know. `seen`: the index in
// island.placed of what the map draws there (MapGround::ObjectSeen), a roof over the cells behind it:
// taken before the nearest, and a house gives its resident. `models`, `away`: as ResidentAt.
MapHit WhatIsAt(const Island& island, const FootprintOf& footprint, float x, float y, float tolerance = 0,
                std::optional<std::size_t> seen = std::nullopt, bool models = true,
                const std::vector<bool>& away = {});
MapHit WhatIsAt(const Island& island, const Catalog* catalog, float x, float y, float tolerance = 0,
                std::optional<std::size_t> seen = std::nullopt, bool models = true,
                const std::vector<bool>& away = {});

// Where the copies of an actor stand: their indexes in island.placed, in the order of the save.
std::vector<std::size_t> CopiesOf(const Island& island, std::uint32_t actor);

// The view of the island's page that shows a cell in its middle, or as near as the map's borders let it:
// zoom, then the centre in fractions of the picture (view_*_bind).
std::array<double, 3> ViewOf(const Position& cell, double zoom);

// What the card of a placed object shows, nullopt when the game's tables do not know the actor.
struct PlaceFacts {
    std::optional<std::string> name;    // ShownName; nullopt: none, or not showable as it is
    std::optional<std::string> caption; // ShownCaption; nullopt: none, or not showable as it is
    std::string icon;                   // "Icon/....bntx.zs", "" when there is no rule for it
};
std::optional<PlaceFacts> PlaceOf(const Catalog& catalog, std::uint32_t actor);

} // namespace tlc
