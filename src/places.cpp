// SPDX-License-Identifier: GPL-3.0-or-later
#include "places.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "inventory.h"
#include "island_map.h"
#include "profile.h"
#include "save_container.h"

namespace tlc {

namespace {

constexpr std::uint32_t Weed = Murmur3("ObjWeed"); // hidden on the map (island_map.cpp)
constexpr std::uint16_t CentreOnly = 1u << 4;

// The footprint with each cell (dx, dy) moved to `to(dx, dy)`.
template <class F>
std::uint16_t Moved(std::uint16_t footprint, F to) {
    std::uint16_t out = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (!((footprint >> ((dy + 1) * 3 + (dx + 1))) & 1))
                continue;
            const auto [nx, ny] = to(dx, dy);
            out = std::uint16_t(out | 1u << ((ny + 1) * 3 + (nx + 1)));
        }
    }
    return out;
}

} // namespace

std::uint16_t TurnedFootprint(std::uint16_t footprint, std::optional<std::int32_t> rot_y) {
    footprint &= 0x1FF;
    const auto half = Moved(footprint, [](int dx, int dy) { return std::pair{-dx, -dy}; });
    const auto quarters = std::uint16_t(Moved(footprint, [](int dx, int dy) { return std::pair{-dy, dx}; }) |
                                        Moved(footprint, [](int dx, int dy) { return std::pair{dy, -dx}; }));
    if (!rot_y)
        return std::uint16_t(footprint | half | quarters);
    switch (((*rot_y % 360) + 360) % 360) {
    case 0:
        return footprint;
    case 180:
        return half;
    case 90:
    case 270:
        return quarters;
    default:
        return std::uint16_t(footprint | half | quarters);
    }
}

std::optional<std::size_t> ObjectAt(const Island& island, const FootprintOf& footprint, float x, float y) {
    if (!island.placed || !footprint || !std::isfinite(x) || !std::isfinite(y) || x < 0 || y < 0 ||
        x >= float(MapWidth) || y >= float(MapHeight)) {
        return std::nullopt;
    }
    const int cx = int(x), cy = int(y);
    std::optional<std::size_t> best;
    float best_distance = 0;
    for (std::size_t i = 0; i < island.placed->size(); ++i) {
        const auto& o = (*island.placed)[i];
        const int dx = cx - o.cell.x, dy = cy - o.cell.y;
        if (o.actor == Weed || dx < -1 || dx > 1 || dy < -1 || dy > 1)
            continue;
        const auto cells = footprint(o.actor);
        if (!cells)
            continue;
        const auto turned = TurnedFootprint(*cells ? *cells : CentreOnly, o.rot_y);
        if (!((turned >> ((dy + 1) * 3 + (dx + 1))) & 1))
            continue;
        const float ex = x - (float(o.cell.x) + 0.5f), ey = y - (float(o.cell.y) + 0.5f);
        const float distance = ex * ex + ey * ey;
        if (!best || distance < best_distance) {
            best = i;
            best_distance = distance;
        }
    }
    return best;
}

namespace {

FootprintOf FootprintsOf(const Catalog& catalog) {
    return [&catalog](std::uint32_t actor) -> std::optional<std::uint16_t> {
        const auto* item = catalog.Find(Shelf::MapObject, actor);
        if (!item)
            return std::nullopt;
        return item->footprint.value_or(CentreOnly); // no region setting: its own cell
    };
}

} // namespace

std::optional<std::size_t> ObjectAt(const Island& island, const Catalog& catalog, float x, float y) {
    return ObjectAt(island, FootprintsOf(catalog), x, y);
}

namespace {

// The house or the object whose cells are nearest to (x, y), within `tolerance` cells.
MapHit Nearest(const Island& island, const FootprintOf& footprint, float x, float y, float tolerance) {
    MapHit hit;
    float best = tolerance * tolerance, best_centre = INFINITY; // squares
    const auto consider = [&](const Position& cell, std::uint16_t cells) {
        const float fx = x - (float(cell.x) + 0.5f), fy = y - (float(cell.y) + 0.5f); // from the centre
        float edge = INFINITY;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (!((cells >> ((dy + 1) * 3 + (dx + 1))) & 1))
                    continue;
                const float ex = std::max(std::fabs(fx - float(dx)) - 0.5f, 0.f);
                const float ey = std::max(std::fabs(fy - float(dy)) - 0.5f, 0.f);
                edge = std::min(edge, ex * ex + ey * ey);
            }
        }
        const float centre = fx * fx + fy * fy;
        if (edge > best || (edge == best && centre >= best_centre))
            return false;
        best = edge, best_centre = centre;
        return true;
    };
    if (island.residents) // its three cells, as ResidentAt
        for (std::size_t i = 0; i < island.residents->size(); ++i)
            if (const auto& h = (*island.residents)[i].house; h && consider(*h, 0x1FF))
                hit.resident = i;
    if (island.placed) {
        for (std::size_t i = 0; i < island.placed->size(); ++i) {
            const auto& o = (*island.placed)[i];
            const float reach = 1.5f + tolerance; // too far to matter: its footprint is not looked up
            if (o.actor == Weed || std::fabs(x - (float(o.cell.x) + 0.5f)) > reach ||
                std::fabs(y - (float(o.cell.y) + 0.5f)) > reach)
                continue;
            const auto cells = footprint(o.actor);
            if (cells && consider(o.cell, TurnedFootprint(*cells ? *cells : CentreOnly, o.rot_y)))
                hit = {std::nullopt, i};
        }
    }
    return hit;
}

} // namespace

MapHit WhatIsAt(const Island& island, const FootprintOf& footprint, float x, float y, float tolerance,
                std::optional<std::size_t> seen, bool models, const std::vector<bool>& away) {
    MapHit hit;
    hit.resident = ResidentAt(island, x, y, models, away);
    if (!hit.resident)
        hit.object = ObjectAt(island, footprint, x, y);
    if (!hit.resident && !hit.object && seen && island.placed && *seen < island.placed->size()) {
        const auto& o = (*island.placed)[*seen];
        for (std::size_t i = 0; island.residents && i < island.residents->size() && !hit.resident; ++i)
            if (const auto& h = (*island.residents)[i].house; h && h->x == o.cell.x && h->y == o.cell.y)
                hit.resident = i;
        if (!hit.resident && o.actor != Weed && footprint && footprint(o.actor))
            hit.object = seen;
    }
    if (!hit.resident && !hit.object && footprint && tolerance > 0 && std::isfinite(tolerance) && std::isfinite(x) &&
        std::isfinite(y))
        hit = Nearest(island, footprint, x, y, tolerance);
    return hit;
}

MapHit WhatIsAt(const Island& island, const Catalog* catalog, float x, float y, float tolerance,
                std::optional<std::size_t> seen, bool models, const std::vector<bool>& away) {
    return WhatIsAt(island, catalog ? FootprintsOf(*catalog) : FootprintOf{}, x, y, tolerance, seen, models, away);
}

std::vector<std::size_t> CopiesOf(const Island& island, std::uint32_t actor) {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; island.placed && i < island.placed->size(); ++i)
        if ((*island.placed)[i].actor == actor)
            out.push_back(i);
    return out;
}

std::array<double, 3> ViewOf(const Position& cell, double zoom) {
    // Where the host would stop it (pan_bounds); in the middle of what is narrower than the screen.
    const auto centre = [&](double at, double from, double to) {
        const double half = 0.5 / zoom;
        return from + half < to - half ? std::clamp(at, from + half, to - half) : (from + to) / 2;
    };
    return {zoom, centre((cell.x + 0.5) / MapWidth, 0, 1), centre(MapV(cell.y + 0.5), MapV(0), MapV(MapHeight))};
}

std::optional<PlaceFacts> PlaceOf(const Catalog& catalog, std::uint32_t actor) {
    const auto* item = catalog.Find(Shelf::MapObject, actor);
    if (!item)
        return std::nullopt;
    PlaceFacts out;
    if (item->name)
        out.name = ShownName(*item->name);
    if (item->caption)
        out.caption = ShownCaption(*item->caption);
    out.icon = IconPath(*item).value_or("");
    return out;
}

} // namespace tlc
