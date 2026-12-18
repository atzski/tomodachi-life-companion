// SPDX-License-Identifier: GPL-3.0-or-later
#include "walkers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <queue>

#include "catalog.h"
#include "creations.h"
#include "map_scene.h"
#include "places.h"

namespace tlc {
namespace {

constexpr int W = WalkGrid::W, H = WalkGrid::H;

// Ours, all of them.
constexpr float Cadence = 1.25f;          // whole walks per second; the game's lasts 32 pictures
constexpr int PauseLeast = 2000, PauseMost = 6000; // ms
constexpr int HomeOneIn = 4;              // one goal in four is their own door
constexpr int Apart = 3;                  // cells between two who stop
constexpr int HeldApart = 4;              // and around the one the player looks at
constexpr int GoalLeast = 3, GoalMost = 14; // cells, how far a goal is
constexpr int Tries = 24;
constexpr int DoorReach = 4;              // cells from the middle of a house to where its people come out
constexpr int StartReach = 6;             // cells around a door where somebody stands, to start beside it
constexpr int RoomLeast = 8;              // free cells around a door, to be worth a walk
constexpr int StuckWait = 400, StuckMost = 4; // ms, times
constexpr float BodyHalf = 0.6f;          // cells
constexpr float SandDrop = 0.5f;          // the beach is one unit lower (map_scene.cpp)

constexpr std::array<std::array<int, 2>, 8> Ways{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, -1}, {-1, -1}, {1, 1}, {-1, 1}}};

bool Inside(int x, int y) {
    return x >= 0 && y >= 0 && x < W && y < H;
}
std::size_t Index(int x, int y) {
    return std::size_t(y) * std::size_t(W) + std::size_t(x);
}
int Far(Position a, Position b) {
    return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y));
}
bool Same(Position a, Position b) {
    return a.x == b.x && a.y == b.y;
}

std::uint64_t Mix(std::uint64_t v) { // splitmix64
    v += 0x9E3779B97F4A7C15u;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9u;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBu;
    return v ^ (v >> 31);
}

} // namespace

// ---- Where they can walk ----

bool WalkGrid::Is(int x, int y, int what) const {
    return Inside(x, y) && cells.size() == std::size_t(W) * std::size_t(H) && (cells[Index(x, y)] & what) == what;
}

bool WalkGrid::CanStep(int x, int y, int dx, int dy) const {
    const int tx = x + dx, ty = y + dy;
    if (!IsFree(x, y) || !IsFree(tx, ty))
        return false;
    const bool crosses = Is(x, y, Sand) != Is(tx, ty, Sand);
    if (dx != 0 && dy != 0)
        return !crosses && IsFree(tx, y) && IsFree(x, ty) && Is(tx, y, Sand) == Is(x, y, Sand) &&
               Is(x, ty, Sand) == Is(x, y, Sand);
    return !crosses || Is(x, y, Step) || Is(tx, ty, Step);
}

std::uint16_t WalkGrid::Area(int x, int y) const {
    return Inside(x, y) && areas.size() == std::size_t(W) * std::size_t(H) ? areas[Index(x, y)] : std::uint16_t{0};
}

void WalkGrid::Join() {
    areas.assign(std::size_t(W) * std::size_t(H), 0);
    std::uint16_t next = 0;
    std::vector<Position> open;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            if (!IsFree(x, y) || areas[Index(x, y)])
                continue;
            areas[Index(x, y)] = ++next;
            open.push_back({x, y});
            while (!open.empty()) {
                const auto c = open.back();
                open.pop_back();
                for (std::size_t k = 0; k < 4; ++k) {
                    const int tx = c.x + Ways[k][0], ty = c.y + Ways[k][1];
                    if (CanStep(c.x, c.y, Ways[k][0], Ways[k][1]) && !areas[Index(tx, ty)])
                        areas[Index(tx, ty)] = next, open.push_back({tx, ty});
                }
            }
        }
}

WalkGrid MakeWalkGrid(const Island& island, const GridSource& source, float tall) {
    WalkGrid out;
    if (!island.floor || island.floor->size() != std::size_t(W) * std::size_t(H) || !island.placed || !source.ground ||
        !source.takes || !source.stone || !source.seen)
        return out;
    std::vector<GroundKind> kind(std::size_t(W) * std::size_t(H));
    for (int x = 0; x < W; ++x)
        for (int y = 0; y < H; ++y)
            kind[Index(x, y)] = source.ground((*island.floor)[std::size_t(x) * std::size_t(H) + std::size_t(y)]);
    out.cells.assign(std::size_t(W) * std::size_t(H), 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const auto k = kind[Index(x, y)];
            auto& c = out.cells[Index(x, y)];
            if (k == GroundKind::Sand)
                c = WalkGrid::Free | WalkGrid::Sand;
            if (k != GroundKind::Land)
                continue;
            // Nobody stands on the edge of a quay; the border of the grid is the sea's.
            bool dry = true;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                    dry = dry && Inside(x + dx, y + dy) && kind[Index(x + dx, y + dy)] != GroundKind::Water;
            c = dry ? WalkGrid::Free : 0;
        }
    const auto each = [](const PlacedObject& o, std::uint16_t cells, auto visit) {
        for (int bit = 0; bit < 9; ++bit)
            if (const int x = o.cell.x + bit % 3 - 1, y = o.cell.y + bit / 3 - 1; (cells >> bit & 1) && Inside(x, y))
                visit(x, y);
    };
    // The last line each object stands on: what is seen of it hides whoever is further north.
    std::vector<int> foot(island.placed->size(), -1);
    for (std::size_t i = 0; i < island.placed->size(); ++i) {
        const auto& o = (*island.placed)[i];
        if (!Inside(o.cell.x, o.cell.y) || source.stone(o.actor))
            continue;
        foot[i] = o.cell.y;
        each(o, source.takes(o), [&](int x, int y) {
            out.cells[Index(x, y)] &= std::uint8_t(~WalkGrid::Free);
            foot[i] = std::max(foot[i], y);
        });
    }
    for (const auto& o : *island.placed)
        if (Inside(o.cell.x, o.cell.y) && source.stone(o.actor))
            each(o, 0x1FF, [&](int x, int y) {
                auto& c = out.cells[Index(x, y)];
                c |= WalkGrid::Step;
                // The stone makes the edge of the quay a way, where nothing else stands.
                if (kind[Index(x, y)] == GroundKind::Land && std::none_of(island.placed->begin(), island.placed->end(),
                                                                         [&](const PlacedObject& other) {
                        const int dx = x - other.cell.x, dy = y - other.cell.y;
                        return !source.stone(other.actor) && std::abs(dx) <= 1 && std::abs(dy) <= 1 &&
                               (source.takes(other) >> ((dy + 1) * 3 + dx + 1) & 1);
                    }))
                    c |= WalkGrid::Free;
            });
    constexpr float Look = 0.2f; // MapGround::IdPx
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            auto& c = out.cells[Index(x, y)];
            if (!(c & WalkGrid::Free))
                continue;
            const float fx = float(x) + 0.5f, fy = float(y) + 0.5f + (c & WalkGrid::Sand ? SandDrop : 0);
            bool clear = true;
            for (float dy = 0; clear && dy <= tall; dy += Look)
                for (float dx = -BodyHalf + Look / 2; clear && dx < BodyHalf; dx += Look)
                    if (const auto i = source.seen(fx + dx, fy - dy); i && *i < foot.size())
                        clear = (foot[*i] < y && (dy > 0.3f || foot[*i] < 0)) || (foot[*i] == y && dy > 0.5f && std::abs(dx) > 0.4f);
            if (!clear)
                c &= std::uint8_t(~WalkGrid::Free);
        }
    out.Join();
    return out;
}

WalkGrid MakeWalkGrid(const Island& island, const Catalog& catalog, const MapGround& ground, float tall) {
    constexpr std::uint32_t Weed = Murmur3("ObjWeed"), Stone = Murmur3("ObjStepStone");
    constexpr std::uint16_t CentreOnly = 1 << 4;
    GridSource from;
    from.ground = [&](std::uint32_t floor) { // as map_scene.cpp tells them apart
        if (island.creations && island.creations->Find(floor))
            return GroundKind::Land;
        const auto* item = catalog.Find(Shelf::MapFloor, floor);
        if (!item)
            return GroundKind::Refused;
        if (item->albedo.empty())
            return item->key == "Water" || item->lowland == true ? GroundKind::Water : GroundKind::Refused;
        return item->lowland == true ? GroundKind::Sand : GroundKind::Land;
    };
    from.takes = [&](const PlacedObject& o) -> std::uint16_t {
        if (o.actor == Weed)
            return 0; // not drawn
        const auto* item = catalog.Find(Shelf::MapObject, o.actor);
        return item ? TurnedFootprint(item->footprint.value_or(CentreOnly), o.rot_y) : std::uint16_t{0x1FF};
    };
    from.stone = [](std::uint32_t actor) { return actor == Stone; };
    from.seen = [&](float x, float y) { return ground.ObjectSeen(x, y); };
    return MakeWalkGrid(island, from, tall);
}

std::vector<Position> FindWay(const WalkGrid& grid, Position from, Position to, bool back, std::span<const Position> busy) {
    if (!grid.IsFree(from.x, from.y) || !grid.IsFree(to.x, to.y) || grid.Area(from.x, from.y) != grid.Area(to.x, to.y))
        return {};
    if (Same(from, to))
        return {from};
    // Tenths of a cell. Without a back, walking up is a last resort; a turn costs a little.
    constexpr int Plain = 10, Slanted = 15, UpBlind = 45, Turn = 4;
    const std::size_t count = std::size_t(W) * std::size_t(H);
    std::vector<int> cost(count, 1 << 28);
    std::vector<std::int8_t> came(count, -1);
    std::vector<bool> shut(count);
    for (const auto& b : busy)
        if (Inside(b.x, b.y) && !Same(b, from))
            shut[Index(b.x, b.y)] = true;
    const auto left = [&](int x, int y) { return Plain * std::max(std::abs(x - to.x), std::abs(y - to.y)); };
    using Open = std::pair<int, int>; // estimate, cell: the same order everywhere
    std::priority_queue<Open, std::vector<Open>, std::greater<>> open;
    cost[Index(from.x, from.y)] = 0;
    open.emplace(left(from.x, from.y), int(Index(from.x, from.y)));
    while (!open.empty()) {
        const auto [estimate, cell] = open.top();
        open.pop();
        const int x = cell % W, y = cell / W;
        if (estimate != cost[std::size_t(cell)] + left(x, y))
            continue;
        if (x == to.x && y == to.y)
            break;
        for (int k = 0; k < (back ? 4 : 6); ++k) {
            const int dx = Ways[std::size_t(k)][0], dy = Ways[std::size_t(k)][1];
            if (!grid.CanStep(x, y, dx, dy))
                continue;
            const auto next = Index(x + dx, y + dy);
            if (shut[next])
                continue;
            const int c = cost[std::size_t(cell)] + (k >= 4 ? Slanted : k == 3 && !back ? UpBlind : Plain) +
                          (came[std::size_t(cell)] >= 0 && came[std::size_t(cell)] != k ? Turn : 0);
            if (c < cost[next]) {
                cost[next] = c;
                came[next] = std::int8_t(k);
                open.emplace(c + left(x + dx, y + dy), int(next));
            }
        }
    }
    if (came[Index(to.x, to.y)] < 0)
        return {};
    std::vector<Position> out{to};
    while (!Same(out.back(), from) && out.size() <= count) {
        const auto c = out.back();
        const auto& d = Ways[std::size_t(came[Index(c.x, c.y)])];
        out.push_back({c.x - d[0], c.y - d[1]});
    }
    std::reverse(out.begin(), out.end());
    return out;
}

// ---- The walk ----

std::uint32_t Walkers::Roll(One& one, std::uint32_t sides) {
    one.dice = Mix(one.dice);
    return std::uint32_t((one.dice >> 32) % std::max<std::uint32_t>(sides, 1));
}

std::int64_t Walkers::Pause(One& one) {
    return PauseLeast + std::int64_t(Roll(one, PauseMost - PauseLeast + 1));
}

void Walkers::Set(WalkGrid grid, std::span<const WalkerSeed> people, Gait gait, std::uint64_t seed) {
    grid_ = std::move(grid);
    gait_ = {gait.side > 0.05f ? gait.side : 1, gait.down > 0.05f ? gait.down : 1};
    free_.clear();
    std::vector<int> room;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (const std::size_t a = grid_.Area(x, y)) {
                free_.push_back({x, y});
                room.resize(std::max(room.size(), a + 1));
                ++room[a];
            }
    auto was = std::move(all_);
    all_.clear();
    const auto chosen = people.first(std::min(people.size(), MaxWalkers));
    std::vector<Position> doors, others; // others: where those who were there are, and the newcomers start
    for (const auto& o : was)
        if (std::any_of(chosen.begin(), chosen.end(), [&](const WalkerSeed& who) { return who.slot == o.who.slot; }))
            others.push_back(o.at), others.push_back(o.to);
    for (const auto& who : chosen) {
        if (Has(who.slot))
            continue;
        // The free cell nearest to the front of the house that nobody else took: three cells deep, its door south.
        std::optional<Position> door;
        int best = 1 << 20;
        for (int dy = -DoorReach; dy <= DoorReach; ++dy)
            for (int dx = -DoorReach; dx <= DoorReach; ++dx) {
                const Position c{who.house.x + dx, who.house.y + dy};
                const auto area = grid_.Area(c.x, c.y);
                const int d = std::abs(dx) * 2 + std::abs(dy - 2) * 2 + (dy < 2 ? 3 : 0);
                if (!area || room[area] < RoomLeast || d >= best ||
                    std::any_of(doors.begin(), doors.end(), [&](Position o) { return Far(o, c) < 2; }))
                    continue;
                best = d, door = c;
            }
        if (!door)
            continue;
        doors.push_back(*door);
        const auto old = std::find_if(was.begin(), was.end(), [&](const One& o) { return o.who.slot == who.slot; });
        One one;
        if (old != was.end() && grid_.Area(old->at.x, old->at.y) == grid_.Area(door->x, door->y)) {
            one = std::move(*old);
            // Its way may be shut now: it ends its step if it can, and thinks again.
            if (one.walking && !grid_.CanStep(one.at.x, one.at.y, one.to.x - one.at.x, one.to.y - one.at.y))
                one.walking = false, one.to = one.at, one.until = now_;
            std::size_t good = 0;
            for (Position c = one.to; good < one.way.size() && grid_.CanStep(c.x, c.y, one.way[good].x - c.x, one.way[good].y - c.y);)
                c = one.way[good++];
            one.way.resize(good);
        } else {
            one.dice = Mix(seed ^ Mix(who.slot));
            one.at = one.to = Start(*door, others);
            others.push_back(one.at);
            one.since = now_;
            one.until = now_ + std::int64_t(Roll(one, PauseMost)); // not all at once
        }
        one.who = who;
        one.home = *door;
        all_.push_back(std::move(one));
    }
    if (held_ && !Has(*held_))
        Release();
}

bool Walkers::Has(std::uint32_t slot) const {
    return std::any_of(all_.begin(), all_.end(), [&](const One& o) { return o.who.slot == slot; });
}

Position Walkers::Start(Position door, std::span<const Position> others) const {
    std::optional<Position> out;
    int best = 1 << 20;
    for (int dy = -StartReach; dy <= StartReach; ++dy)
        for (int dx = -StartReach; dx <= StartReach; ++dx) {
            const Position c{door.x + dx, door.y + dy};
            const int d = dx * dx + dy * dy;
            if (d < best && grid_.Area(c.x, c.y) == grid_.Area(door.x, door.y) &&
                std::none_of(others.begin(), others.end(), [&](Position o) { return Far(o, c) < 2; }))
                best = d, out = c;
        }
    return out.value_or(door);
}

// Another stands there, comes there or leaves it; or the two diagonals would cross.
bool Walkers::Taken(const One& me, Position cell) const {
    const Position a{me.at.x, cell.y}, b{cell.x, me.at.y}; // the other corners, when the step is a diagonal
    for (const auto& o : all_)
        if (&o != &me && (Same(o.at, cell) || (o.walking && Same(o.to, cell)) ||
                          (o.walking && a.x != b.x && a.y != b.y &&
                           ((Same(o.at, a) && Same(o.to, b)) || (Same(o.at, b) && Same(o.to, a))))))
            return true;
    return false;
}

float Walkers::LoopsOf(Position from, Position to) const {
    const int dx = std::abs(to.x - from.x), dy = std::abs(to.y - from.y);
    return dx != 0 ? float(dx) / gait_.side : float(dy) / gait_.down;
}

void Walkers::Wait(One& one, std::int64_t ms) {
    one.walking = false;
    one.to = one.at;
    one.since = one.until;
    one.until += ms;
}

void Walkers::Choose(One& one) {
    if (held_) { // no new way while the player looks at someone
        Wait(one, PauseLeast);
        return;
    }
    const auto quiet = [&](Position c) { // nobody stops there
        for (const auto& o : all_)
            if (&o != &one && Far(o.way.empty() ? o.to : o.way.back(), c) < Apart)
                return false;
        return true;
    };
    std::optional<Position> goal;
    if (Roll(one, HomeOneIn) == 0 && Far(one.at, one.home) >= GoalLeast && quiet(one.home))
        goal = one.home;
    const auto area = grid_.Area(one.at.x, one.at.y);
    for (int i = 0; !goal && i < Tries * 8 && !free_.empty(); ++i) {
        const auto c = free_[Roll(one, std::uint32_t(free_.size()))];
        const int far = Far(c, one.at);
        if (far >= GoalLeast && far <= GoalMost + i / Tries * 8 && grid_.Area(c.x, c.y) == area && quiet(c))
            goal = c;
    }
    std::vector<Position> busy;
    for (const auto& o : all_)
        if (&o != &one && !o.walking)
            busy.push_back(o.at);
    auto way = goal ? FindWay(grid_, one.at, *goal, one.who.back, busy) : std::vector<Position>{};
    if (way.size() < 2) {
        Wait(one, Pause(one));
        return;
    }
    way.erase(way.begin());
    one.way = std::move(way);
    one.loops = 0;
    one.stuck = 0;
    Continue(one);
}

void Walkers::Continue(One& one) {
    if (one.way.empty()) {
        Wait(one, Pause(one));
        return;
    }
    const auto next = one.way.front();
    if (held_ && *held_ != one.who.slot) {
        const auto held = std::find_if(all_.begin(), all_.end(), [&](const One& o) { return o.who.slot == *held_; });
        if (held != all_.end() && Far(next, held->at) < HeldApart && Far(next, held->at) <= Far(one.at, held->at)) {
            one.way.clear();
            Wait(one, Pause(one));
            return;
        }
    }
    if (Taken(one, next)) {
        if (++one.stuck > StuckMost) { // face to face: another goal, another way
            one.way.clear();
            one.stuck = 0;
            Wait(one, StuckWait + std::int64_t(Roll(one, PauseLeast)));
            return;
        }
        Wait(one, StuckWait);
        return;
    }
    one.stuck = 0;
    one.way.erase(one.way.begin());
    one.to = next;
    one.walking = true;
    one.since = one.until;
    one.until += std::max<std::int64_t>(1, std::llround(LoopsOf(one.at, next) / Cadence * 1000));
    const int dx = next.x - one.at.x, dy = next.y - one.at.y;
    if (dx != 0)
        one.facing = dx > 0 ? Facing::Right : Facing::Left;
    else if (dy > 0)
        one.facing = Facing::Down;
    else if (one.who.back)
        one.facing = Facing::Up;
    else if (one.facing != Facing::Left)
        one.facing = Facing::Right;
}

void Walkers::Advance(std::int64_t ms) {
    const std::int64_t end = now_ + std::max<std::int64_t>(ms, 0);
    for (;;) {
        // The next thing that happens; at the same time, the first of the list.
        One* one = nullptr;
        for (auto& o : all_)
            if (o.until <= end && !(held_ && *held_ == o.who.slot) && (!one || o.until < one->until))
                one = &o;
        if (!one)
            break;
        if (one->walking) {
            one->loops += LoopsOf(one->at, one->to);
            one->at = one->to;
            one->walking = false;
        }
        one->way.empty() ? (one->loops > 0 ? (one->loops = 0, Continue(*one)) : Choose(*one)) : Continue(*one);
    }
    now_ = end;
}

bool Walkers::Hold(std::uint32_t slot) {
    if (held_ == slot)
        return true;
    if (!Has(slot))
        return false;
    Release();
    held_ = slot;
    held_at_ = now_;
    return true;
}

void Walkers::Release() {
    if (!held_)
        return;
    for (auto& o : all_)
        if (o.who.slot == *held_)
            o.since += now_ - held_at_, o.until += now_ - held_at_;
    held_.reset();
}

void Walkers::Now(std::vector<Stroller>& out) const {
    out.clear();
    for (const auto& o : all_) {
        const bool held = held_ && *held_ == o.who.slot;
        const std::int64_t at = held ? held_at_ : now_;
        const float done = o.walking && o.until > o.since ? std::clamp(float(at - o.since) / float(o.until - o.since), 0.f, 1.f) : 0;
        const auto drop = [&](Position c) { return grid_.Is(c.x, c.y, WalkGrid::Sand) ? SandDrop : 0.f; };
        Stroller s;
        s.slot = o.who.slot;
        s.x = float(o.at.x) + 0.5f + done * float(o.to.x - o.at.x);
        s.y = float(o.at.y) + 0.5f + drop(o.at) + done * (float(o.to.y - o.at.y) + drop(o.to) - drop(o.at));
        if (o.walking && !held) {
            s.facing = o.facing;
            const float loops = o.loops + done * LoopsOf(o.at, o.to);
            s.step = int((loops - std::floor(loops)) * FigureSheet::Steps) % FigureSheet::Steps;
        }
        out.push_back(s);
    }
    std::stable_sort(out.begin(), out.end(), [](const Stroller& a, const Stroller& b) { return a.y < b.y; });
}

std::vector<Stroller> Walkers::Now() const {
    std::vector<Stroller> out;
    Now(out);
    return out;
}

std::optional<std::uint32_t> WalkerAt(std::span<const Stroller> all, float x, float y, float cell_px, float tall, float reach, float squash) {
    std::optional<std::uint32_t> out;
    float best = 0;
    if (!std::isfinite(x) || !std::isfinite(y) || !(cell_px > 0))
        return out;
    for (const auto& s : all) {
        const float dx = std::abs(x - s.x) * cell_px, dy = std::abs(y - (s.y - tall / 2 / squash)) * cell_px * squash;
        const bool on = dx <= std::max(reach, BodyHalf * cell_px) && dy <= std::max(reach, tall * cell_px / 2);
        const float d = dx * dx + dy * dy;
        if (on && (!out || d < best))
            out = s.slot, best = d;
    }
    return out;
}

} // namespace tlc
