// SPDX-License-Identifier: GPL-3.0-or-later
// The residents who stroll on the map: those we do not know to be at home (living_map.h). Their walk is ours: the save does not say where they are, the player
// knows it, and no text ever says it. It only goes where the island lets it, and only time moves it: the same
// steps, whatever is on screen. No Eden dependency. Moving and placing are fast enough for sample; the grid
// and the choice of who walks belong to a new save.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "figures.h"
#include "island.h"

namespace tlc {

class Catalog;
struct MapGround;

// ---- Where they can walk ----

enum class GroundKind : std::uint8_t { Refused, Land, Sand, Water };

struct WalkGrid {
    static constexpr int W = int(MapWidth), H = int(MapHeight);
    enum : std::uint8_t {
        Free = 1,
        Sand = 2, // lies half a cell lower on the map
        Step = 4, // at a stepping stone: where land and sand meet on foot
    };
    std::vector<std::uint8_t> cells;  // y * W + x; empty: nowhere
    std::vector<std::uint16_t> areas; // which free cells can reach each other, from 1; 0: refused

    bool Is(int x, int y, int what) const;
    bool IsFree(int x, int y) const { return Is(x, y, Free); }
    // From a cell to one that touches it. No corner is cut, and land meets sand only at a stepping stone.
    bool CanStep(int x, int y, int dx, int dy) const;
    std::uint16_t Area(int x, int y) const;
    // Fills `areas` from `cells`.
    void Join();
};

// What the grid is made from; the game's tables answer in the real one.
struct GridSource {
    std::function<GroundKind(std::uint32_t floor)> ground;
    // Cells a placed object takes (places.h TurnedFootprint: bit (dy + 1) * 3 + dx + 1).
    std::function<std::uint16_t(const PlacedObject&)> takes;
    std::function<bool(std::uint32_t actor)> stone; // a stepping stone: walked on
    // The object seen at a place of the map, in cells (MapGround::ObjectSeen).
    std::function<std::optional<std::size_t>(float x, float y)> seen;
};

// Refused: water, the edge of a quay, what is placed, and every cell where a figure `tall` cells high would
// hide something that stands before it.
WalkGrid MakeWalkGrid(const Island& island, const GridSource& source, float tall);
WalkGrid MakeWalkGrid(const Island& island, const Catalog& catalog, const MapGround& ground, float tall);

// The way from a cell to another, both included; empty: none. `back`: the figure can be seen from behind;
// without it, it goes up by the diagonals. `busy`: cells taken by others.
std::vector<Position> FindWay(const WalkGrid& grid, Position from, Position to, bool back,
                              std::span<const Position> busy = {});

// ---- Who walks ----

inline constexpr std::size_t MaxWalkers = 12;

struct WalkerSeed {
    std::uint32_t slot = 0;
    Position house{};
    bool back = false; // FigureSheet::Back
    bool operator==(const WalkerSeed& o) const {
        return slot == o.slot && house.x == o.house.x && house.y == o.house.y && back == o.back;
    }
};

// ---- The walk ----

// How far a figure goes in a whole walk (FigureSheet::Steps pictures), in cells: FigureMaker::Stride / MapCellPx.
struct Gait {
    float side = 1, down = 0.65f;
};

struct Stroller {
    std::uint32_t slot = 0;
    float x = 0, y = 0; // its feet, in cells of the picture of the map
    Facing facing = Facing::Down;
    int step = -1; // picture of FigureSheet::At; -1: FigureSheet::stand
};

class Walkers {
public:
    static constexpr std::int64_t MostAtOnce = 30'000; // ms: what a caller back from a long stop should ask at most (ours)

    // A new island or new people: who was there goes on from the same place, if it still can be walked on.
    // `seed`: anything that stays the same for an island.
    void Set(WalkGrid grid, std::span<const WalkerSeed> people, Gait gait, std::uint64_t seed);
    // Time passes, in milliseconds. Any cutting of the same time gives the same steps.
    void Advance(std::int64_t ms);

    // One stops where it is and faces us; the others finish their way without coming near, and choose no other.
    bool Hold(std::uint32_t slot);
    void Release();
    std::optional<std::uint32_t> Held() const { return held_; }

    // Everyone, north first: the order of drawing.
    std::vector<Stroller> Now() const;
    void Now(std::vector<Stroller>& out) const; // keeps its memory
    // Who has no cell before their door is not here, and keeps the marker of their house.
    bool Has(std::uint32_t slot) const;
    std::size_t Size() const { return all_.size(); }

private:
    struct One {
        WalkerSeed who;
        Position home{}, at{}, to{}; // `to`: the cell it goes to; at: it waits
        std::vector<Position> way;   // what is left after `to`
        std::int64_t since = 0, until = 0; // of the step or of the wait
        std::uint64_t dice = 0;
        float loops = 0; // whole walks done since it left
        Facing facing = Facing::Down;
        bool walking = false;
        int stuck = 0;
    };
    bool Taken(const One& me, Position cell) const;
    // Where a newcomer stands first: its door, or beside it when someone is there.
    Position Start(Position door, std::span<const Position> others) const;
    void Choose(One& one);   // the end of a wait
    void Continue(One& one); // a cell is reached: the next one, or a wait
    void Wait(One& one, std::int64_t ms);
    std::int64_t Pause(One& one);
    float LoopsOf(Position from, Position to) const;
    std::uint32_t Roll(One& one, std::uint32_t sides);

    WalkGrid grid_;
    std::vector<Position> free_;
    Gait gait_;
    std::vector<One> all_;
    std::int64_t now_ = 0;
    std::optional<std::uint32_t> held_;
    std::int64_t held_at_ = 0;
};

// The figure under a tap at (x, y), in cells: the nearest, when the tap is on it or less than 30 pixels of
// the screen from its middle. `cell_px`: a cell on the screen; `tall`: of a figure, in cells.
// `reach`: pixels of the screen around the middle of the figure, at least; TouchPx beside anything else under the finger.
inline constexpr float TouchPx = 48, WideTouchPx = 96; // ours: refused on the Thor 71 px from where they were taken 0.5 s later
std::optional<std::uint32_t> WalkerAt(std::span<const Stroller> all, float x, float y, float cell_px, float tall, float reach = TouchPx, float squash = 1);

} // namespace tlc
