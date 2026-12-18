// SPDX-License-Identifier: GPL-3.0-or-later
// The island seen from above, rebuilt from the save: the game's own floor textures and edge masks
// (FloorModel, Tex/), brought to the colours of the game's floor icons; the sea, shore and walls of
// the 3D island in colours measured on a capture of the game; buildings and decorations with their
// icons; the residents' houses marked as the game marks them (Island_HouseMiiFace_00). The game has
// no 2D map of its own (docs/ASSETS.md, docs/DESIGN_SYSTEM.md §Carte).
// This is the quick map, shown until the one of the game's models (map_scene.h) is ready; the
// balloons of both are drawn here.
// No dependency on Eden. Loading and drawing are slow: never from sample or tick.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "catalog.h"
#include "game_files.h"
#include "island.h"

namespace tlc {

inline constexpr int MapCellPx = 20;                     // the island's page: 2400 x 1600
inline constexpr int MapPictureWidth = int(MapWidth) * MapCellPx, MapPictureHeight = int(MapHeight) * MapCellPx;
// The host takes pictures of 4096 x 4096 and 16 MiB at most (docs/ARCHITECTURE.md).
static_assert(MapPictureWidth <= 4096 && MapPictureHeight <= 4096 &&
              std::size_t(MapPictureWidth) * std::size_t(MapPictureHeight) * 4 <= std::size_t{16} << 20);

// The island's page is seen from 45 degrees: the models are drawn over square cells, a unit of height as long as a unit
// of ground, so both lose the same share, the sine of that angle, and things get the width of their models.
inline constexpr float MapSquash = 0.70710678f;
// Where a row of cells is down the island's page, 0 to 1, and back: the island in the middle, the sea of its edge
// beyond. The host never shows that (manifest.json, terrain: pan_bounds, min_zoom).
constexpr double MapV(double y) { return 0.5 + (y - MapHeight / 2.) / MapHeight * MapSquash; }
constexpr double MapRow(double v) { return MapHeight / 2. + (v - 0.5) * MapHeight / MapSquash; }
inline constexpr double MapMinZoom = 1.42;

// Part of the island drawn in a picture: `cell_px` pixels per cell, `x0`, `y0` the cell at the
// top-left corner (fractions allowed). North is up (ActorOnGridRegionSetting: North = Z - 1).
struct MapView {
    float x0 = 0, y0 = 0;
    float cell_px = MapCellPx;
    int width = MapPictureWidth, height = MapPictureHeight;
    float squash = 1; // a cell is so much less high than wide
};
// The island's page.
inline MapView PageView() { return {0, float(MapRow(0)), MapCellPx, MapPictureWidth, MapPictureHeight, MapSquash}; }

// The `width` x `height` pixels around a resident's house, kept on the island.
MapView HouseView(const Position& house, int width, int height, float cell_px);

struct MapGround; // map_scene.h

// The cells of the residents' houses, nullopt when no house is known: where the map opens.
struct CellBox {
    int x0, y0, x1, y1; // inclusive
};
std::optional<CellBox> HousesArea(const Island& island);

// The resident whose house is at this cell, or whose marker is drawn there; the first of a shared
// house. `x`, `y` in cells. `models`: the map of models is shown, on which a house is taller. `away`: as
// MapArt::Draw; their house answers, not the marker that is no longer drawn.
std::optional<std::size_t> ResidentAt(const Island& island, float x, float y, bool models = true,
                                      const std::vector<bool>& away = {});

// Where Draw puts the marker of each resident's home: the middle of its balloon and its size, in cells. nullopt: no
// house, or they stroll. `ground` as in Draw; without it the top of the house's icon is the one ResidentAt knows.
struct MarkerSpot {
    float x, y, width, height;
};
std::vector<std::optional<MarkerSpot>> MarkerSpots(const Island& island, const MapGround* ground, const std::vector<bool>& away);

// Hatching of a cell whose look is unknown (UGC and RoomInvalid have neither texture nor icon): our
// own sign, not a colour of the game, white with lines in the grey of our "Indisponible" (game_art.cpp Grey, sRGB 152).
// `x`, `y` in pixels of the picture.
bool Hatched(int x, int y);
inline constexpr std::uint8_t HatchBack[3]{255, 255, 255}, HatchLine[3]{152, 152, 152};

// The game's floor edges (FloorModel Edge*MaskTextureName, BC4), white where the floor lies: Corner
// covers the top-left corner, Line the left half, LShape all but the bottom-right corner. We lay them
// on the grid shifted by half a cell: a tile goes from the centres of four cells, and the cells that
// hold the floor (bits below) pick the shape and its mirror. Probable, not proven (KNOWN_ISSUES.md).
inline constexpr int EdgeTopLeft = 1, EdgeTopRight = 2, EdgeBottomLeft = 4, EdgeBottomRight = 8;
struct EdgeMasks {
    Mask line, corner, lshape;
};
// How much of the tile at (fx, fy), each in [0, 1), the floor covers. Without masks, the cells' own
// square edges.
float EdgeCover(const EdgeMasks& masks, int bits, float fx, float fy);
// A mask brought to `size` x `size` by averaging the texels whose centres fall in each new texel.
Mask Shrink(const Mask& m, int size);

class MapArt {
public:
    // Measures the floors, reads their textures and edges, and cuts out the icons that `island` uses.
    // Null when the catalogue has no floor or object table. Without an ASTC decoder the icons and
    // the textures, hence the floors, are unavailable.
    static std::shared_ptr<const MapArt> Load(const CatalogReader& read, const Catalog& catalog,
                                              const AstcDecoder& astc, const Island& island);

    // Whether every floor and object of `island` was looked at by Load.
    bool Covers(const Island& island) const;

    // `faces`: the residents' portraits, in the order of island.residents, null when unseen. `ground`: this
    // island drawn from the game's models; null, the ground and the icons of this class. `away`: the residents
    // who stroll (walkers.h), same order: no marker over their house.
    Picture Draw(const Island& island, const std::vector<const Picture*>& faces, const MapView& view,
                 const MapGround* ground = nullptr, const std::vector<bool>& away = {}) const;

    // sRGB colour measured on Icon/Floor_<name>, 0xRRGGBB; nullopt when there is no icon to measure.
    std::optional<std::uint32_t> FloorColour(std::uint32_t floor) const;
    // A floor of the island is drawn hatched.
    bool HasGaps(const Island& island) const;

    struct Counts {
        int floors = 0, floors_measured = 0, actors = 0, sprites = 0;
        int textures = 0, edges = 0; // floor textures and edge mask sets read
        bool markers = false; // the game's balloon was read
    };
    const Counts& Stats() const { return counts_; }
    std::size_t Bytes() const; // of its pictures

private:
    struct Sprite {
        Rgba image;    // the icon, trimmed to its visible pixels
        float cells;   // its longer side, in cells
        float lift;    // drawn this many cells above its cell's centre
    };
    struct Actor {
        std::optional<Sprite> sprite;
        bool hidden = false;
    };
    const Sprite* SpriteOf(const Island& island, const PlacedObject& o) const;
    // Sea, shore, floors and walls of the view, into `rgba` (view.width x view.height x 4).
    void DrawGround(const Island& island, const MapView& view, std::uint8_t* rgba) const;

    // What is known of a floor of the island.
    struct Floor {
        std::optional<std::uint32_t> colour; // measured on Icon/Floor_<name>
        std::optional<Rgba> ground;          // its texture, GroundTexels square for GroundCells cells
        std::int32_t priority = 0;
        std::uint8_t role = 0;               // see island_map.cpp
        int edges = -1;                      // in edges_
    };
    std::unordered_map<std::uint32_t, Floor> floors_;
    std::vector<EdgeMasks> edges_;
    std::unordered_map<std::uint32_t, Actor> actors_;
    std::unordered_map<int, std::optional<Sprite>> houses_; // HouseOneRoom_<type>, by personality; tried
    Mask balloon_, line_, silhouette_;
    Counts counts_;
};

} // namespace tlc
