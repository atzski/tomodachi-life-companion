// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The residents who stroll: the reader of
// animations on a file made up here, the cut-out of a portrait drawn here, the grid, the walk and its rules.
// With a RomFS: the game's walk, and figures dressed as in the save.
namespace walk_test {

using tlc::Position, tlc::WalkGrid;

// One animation, "Go", of 8 frames, with one bone, "Foot", which moves along z by the keys given.
Bytes AnimationFile(const std::vector<std::array<float, 3>>& keys, std::uint16_t kind = 0) {
    Bytes out(0xE8, 0);
    const auto put = [&](std::size_t at, std::uint64_t v, int n) {
        out.resize(std::max(out.size(), at + std::size_t(n)));
        for (int i = 0; i < n; ++i)
            out[at + std::size_t(i)] = std::uint8_t(v >> (8 * i));
    };
    const auto number = [&](std::size_t at, float v) { put(at, std::bit_cast<std::uint32_t>(v), 4); };
    const auto text = [&](std::size_t at, std::string_view s) {
        put(at, s.size(), 2);
        for (std::size_t i = 0; i <= s.size(); ++i)
            put(at + 2 + i, i < s.size() ? std::uint8_t(s[i]) : 0, 1);
    };
    std::copy_n("FRES    ", 8, out.begin());
    put(8, 0x000A0202, 4), put(12, 0xFEFF, 2);
    constexpr std::size_t Move = 0x100, Bone = 0x180, Curve = 0x200, Names = 0x240, Base = 0x260, Times = 0x280;
    const std::size_t values = Times + keys.size() * 4;
    put(0x58, Move, 8), put(0xE2, 1, 2);
    text(Names, "Go"), text(Names + 8, "Foot");
    std::copy_n("FSKA", 4, (put(Move, 0, 8), out.begin() + Move));
    put(Move + 4, 1 << 12, 4), put(Move + 8, Names, 8), put(Move + 0x28, Bone, 8), put(Move + 0x40, 8, 4), put(Move + 0x4C, 1, 2);
    put(Bone, Names + 8, 8), put(Bone + 8, Curve, 8), put(Bone + 16, Base, 8), put(Bone + 0x28, 0x20, 4), put(Bone + 0x2E, 1, 1);
    number(Base, 1), number(Base + 4, 2), number(Base + 8, 3);
    put(Curve, Times, 8), put(Curve + 8, values, 8), put(Curve + 16, kind, 2), put(Curve + 18, keys.size(), 2);
    put(Curve + 20, 0x18, 4), number(Curve + 0x24, 1), number(Curve + 0x28, 0);
    for (std::size_t i = 0; i < keys.size(); ++i)
        number(Times + i * 4, keys[i][0]), number(values + i * 8, keys[i][1]), number(values + i * 8 + 4, keys[i][2]);
    put(0x1C, out.size(), 4);
    return out;
}

void TestAnimation() {
    const std::vector<std::array<float, 3>> keys{{0, 0, 0}, {4, 8, 0}, {4, 8, -2}, {8, 0, -2}};
    const auto go = tlc::ReadAnimation(AnimationFile(keys), "Go");
    CHECK(go && go->frames == 8 && go->bones.size() == 1 && go->bones[0].name == "Foot" && go->bones[0].move && !go->bones[0].turn);
    CHECK(!tlc::ReadAnimation(AnimationFile(keys), "Other") && !tlc::ReadAnimation({}, "Go"));
    CHECK(!tlc::ReadAnimation(AnimationFile(keys, 0x10), "Go")); // another kind of curve: refused, not guessed
    const auto file = AnimationFile(keys);
    for (std::size_t n = 0; n < file.size(); n += 3)
        CHECK(!tlc::ReadAnimation({file.data(), n}, "Go"));
    if (!go)
        return;
    tlc::Model rig;
    for (const auto& [name, parent] : {std::pair{"Root", -1}, {"Foot", 0}, {"Nail", 1}}) {
        tlc::ModelBone b;
        b.name = name, b.parent = parent;
        b.rest.at = {0, parent < 0 ? 5.f : 0.f, parent == 1 ? 1.f : 0.f};
        b.world = parent < 0 ? b.rest.Matrix() : rig.bones[std::size_t(parent)].world * b.rest.Matrix();
        rig.bones.push_back(b);
    }
    const auto z = [&](float frame, const char* bone) { return tlc::PoseAt(rig, &*go, frame).at(bone).Move({}).z; };
    CHECK(std::abs(z(0, "Foot")) < 1e-5f && std::abs(z(2, "Foot") - 4) < 1e-5f && std::abs(z(6, "Foot") - 4) < 1e-5f);
    CHECK(std::abs(z(10, "Foot") - 4) < 1e-5f && std::abs(z(-6, "Foot") - 4) < 1e-5f && std::abs(z(4, "Nail") - 9) < 1e-5f); // it loops
    CHECK(std::abs(tlc::PoseAt(rig, &*go, 0).at("Foot").Move({}).y - 7) < 1e-5f); // its own base, on its parent
    CHECK(std::abs(tlc::PoseAt(rig, nullptr, 3).at("Foot").Move({}).z) < 1e-5f);
    // A corner held by two bones goes half the way of each.
    tlc::ModelMesh mesh;
    mesh.at = {{0, 5, 0}}, mesh.normal = {{0, 1, 0}}, mesh.holds.resize(1);
    mesh.holds[0].bone[0] = 0, mesh.holds[0].bone[1] = 1, mesh.holds[0].share[0] = mesh.holds[0].share[1] = 0.5f;
    rig.meshes.push_back(mesh);
    const auto moved = tlc::Carried(rig, tlc::PoseAt(rig, &*go, 4));
    CHECK(moved.size() == 1 && std::abs(moved[0].at[0].z - 4) < 1e-4f && std::abs(moved[0].normal[0].y - 1) < 1e-4f);
}

// A face, its hair of any colour, braids that hang beside the neck, a bust; smooth edges on the paper.
tlc::Picture Portrait(std::array<int, 3> hair) {
    constexpr int N = tlc::PortraitSize, Fine = 4;
    tlc::Picture p{std::uint32_t(N), std::uint32_t(N), Bytes(std::size_t(N) * N * 4, 255)};
    const auto in = [](float x, float y, float cx, float cy, float rx, float ry) {
        return (x - cx) * (x - cx) / (rx * rx) + (y - cy) * (y - cy) / (ry * ry) < 1;
    };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            int sum[3]{};
            for (int k = 0; k < Fine * Fine; ++k) {
                const float fx = float(x) + (float(k % Fine) + .5f) / Fine, fy = float(y) + (float(k / Fine) + .5f) / Fine;
                std::array<int, 3> c{tlc::PortraitGround[0], tlc::PortraitGround[1], tlc::PortraitGround[2]};
                if (in(fx, fy, 118, 250, 34, 46))
                    c = {40, 60, 120};
                if (in(fx, fy, 118, 125, 60, 62) || (std::abs(std::abs(fx - 118) - 52) < 6 && fy > 125 && fy < 222))
                    c = hair;
                if (in(fx, fy, 118, 140, 46, 59))
                    c = {246, 199, 146};
                if (in(fx, fy, 118, 130, 9, 9))
                    c = {tlc::PortraitGround[0], tlc::PortraitGround[1], tlc::PortraitGround[2]}; // a yellow thing on the face
                for (std::size_t i = 0; i < 3; ++i)
                    sum[i] += c[i];
            }
            for (std::size_t i = 0; i < 3; ++i)
                p.rgba[(std::size_t(y) * N + std::size_t(x)) * 4 + i] = std::uint8_t(sum[i] / (Fine * Fine));
        }
    return p;
}

void TestHead() {
    for (const std::array<int, 3> hair : {std::array{30, 28, 30}, {84, 54, 40}, {240, 205, 120}, {250, 220, 140}}) {
        const auto picture = Portrait(hair);
        const auto head = tlc::HeadOf(picture);
        CHECK(head && head->width == tlc::PortraitSize);
        if (!head)
            continue;
        const auto alpha = [&](int x, int y) { return int(head->pixels[(std::size_t(y) * tlc::PortraitSize + std::size_t(x)) * 4 + 3]); };
        CHECK(alpha(2, 2) == 0 && alpha(118, 30) == 0 && alpha(234, 120) == 0);
        CHECK(alpha(118, 75) == 255 && alpha(70, 110) == 255 && alpha(118, 160) == 255); // hair, hair at the side, cheek
        CHECK(alpha(118, 130) == 255);                                                   // yellow, but not the paper
        CHECK(alpha(66, 215) == 255 && alpha(118, 215) == 0 && alpha(118, 230) == 0);    // a braid stays, the bust goes
        // Nothing yellow is left on the edge: it would shine on the map.
        int seen = 0, yellow = 0;
        for (int y = 1; y < 190; ++y)
            for (int x = 1; x + 1 < tlc::PortraitSize; ++x)
                if (alpha(x, y) > 100 && (alpha(x - 1, y) == 0 || alpha(x + 1, y) == 0)) {
                    const auto* c = head->pixels.data() + (std::size_t(y) * tlc::PortraitSize + std::size_t(x)) * 4;
                    const auto off = [&](const auto& to) { return std::abs(c[0] - to[0]) + std::abs(c[1] - to[1]) + std::abs(c[2] - to[2]); };
                    ++seen, yellow += off(hair) > 40 && off(tlc::PortraitGround) < 40;
                }
        CHECK(seen > 150 && yellow == 0);
        const auto skin = tlc::SkinOf(picture);
        CHECK(skin && std::abs((*skin)[0] - 246) < 3 && std::abs((*skin)[1] - 199) < 3 && std::abs((*skin)[2] - 146) < 3);
    }
    tlc::Picture paper{std::uint32_t(tlc::PortraitSize), std::uint32_t(tlc::PortraitSize), {}};
    for (int i = 0; i < tlc::PortraitSize * tlc::PortraitSize; ++i)
        for (const int c : {int(tlc::PortraitGround[0]), int(tlc::PortraitGround[1]), int(tlc::PortraitGround[2]), 255})
            paper.rgba.push_back(std::uint8_t(c));
    CHECK(!tlc::HeadOf(paper) && !tlc::SkinOf(paper) && !tlc::HeadOf({4, 4, Bytes(64)}));
}

// Letters: '~' water, '.' land, ':' sand, '?' unknown, 'T' a tree four cells high, 'S' a stepping stone on
// land, 's' one on sand. A picture of the map around (30, 20); the rest is sea.
constexpr int AtX = 30, AtY = 20;
enum : std::uint32_t { Sea = 1, Soil, Beach, Odd, Tree = 10, Stone };

struct Place {
    tlc::Island island;
    tlc::GridSource source;
};
Place MakePlace(const std::vector<std::string>& rows) {
    Place out;
    out.island.floor.emplace(std::size_t(WalkGrid::W) * std::size_t(WalkGrid::H), Sea);
    out.island.placed.emplace();
    for (std::size_t y = 0; y < rows.size(); ++y)
        for (std::size_t x = 0; x < rows[y].size(); ++x) {
            const char c = rows[y][x];
            (*out.island.floor)[(x + AtX) * std::size_t(WalkGrid::H) + y + AtY] =
                c == '~' ? Sea : c == ':' || c == 's' ? Beach : c == '?' ? Odd : Soil;
            if (c == 'T' || c == 'S' || c == 's')
                out.island.placed->push_back({c == 'T' ? Tree : Stone, {int(x) + AtX, int(y) + AtY}, 0, {}, 0});
        }
    out.source.ground = [](std::uint32_t f) {
        return f == Sea ? tlc::GroundKind::Water : f == Soil ? tlc::GroundKind::Land : f == Beach ? tlc::GroundKind::Sand : tlc::GroundKind::Refused;
    };
    out.source.takes = [](const tlc::PlacedObject&) { return std::uint16_t(1 << 4); };
    out.source.stone = [](std::uint32_t a) { return a == Stone; };
    const auto placed = *out.island.placed;
    out.source.seen = [placed](float x, float y) -> std::optional<std::size_t> {
        for (std::size_t i = placed.size(); i-- > 0;)
            if (placed[i].actor == Tree && int(std::floor(x)) == placed[i].cell.x && y < float(placed[i].cell.y + 1) && y > float(placed[i].cell.y - 3))
                return i;
        return std::nullopt;
    };
    return out;
}
WalkGrid Grid(const std::vector<std::string>& rows) {
    const auto p = MakePlace(rows);
    return tlc::MakeWalkGrid(p.island, p.source, 3.2f);
}
bool FreeAt(const WalkGrid& g, int x, int y) {
    return g.IsFree(AtX + x, AtY + y);
}

std::vector<std::string> Town(int w, int h) {
    std::vector<std::string> out(std::size_t(h), std::string(std::size_t(w), '.'));
    for (auto& row : out)
        row = "~" + row + "~";
    for (int y = 4; y + 3 < h; y += 7)
        for (int x = 5; x + 3 < w; x += 6)
            out[std::size_t(y)][std::size_t(x)] = 'T';
    const auto at = out[0].size() / 2;
    std::string last = out.back(), sand(out[0].size(), ':');
    last[at] = 'S';
    out.back() = last;
    sand.front() = sand.back() = '~';
    out.push_back(sand), out.push_back(sand);
    return out;
}

void TestGrid() {
    const auto g = Grid({
        "~~~~~~~~~~~~~~",
        "~............~",
        "~............~",
        "~............~",
        "~............~",
        "~.....T......~",
        "~............~",
        "~...?........~",
        "~............~",
        "~~~~~~~~::::::",
        "~~~~~~~~::::::",
    });
    CHECK(FreeAt(g, 3, 3) && !FreeAt(g, 1, 3) && !FreeAt(g, 3, 1) && !FreeAt(g, 0, 0)); // the quay is not walked on
    CHECK(!FreeAt(g, 6, 5) && !FreeAt(g, 4, 7));
    CHECK(!FreeAt(g, 6, 4) && !FreeAt(g, 6, 3) && FreeAt(g, 6, 6)); // behind the tree; before it
    CHECK(FreeAt(g, 4, 4) && FreeAt(g, 8, 4));
    CHECK(FreeAt(g, 9, 10) && g.Is(AtX + 9, AtY + 10, WalkGrid::Sand));
    CHECK(g.Area(AtX + 3, AtY + 3) != 0 && g.Area(AtX + 3, AtY + 3) != g.Area(AtX + 10, AtY + 10)); // no stone, no way down
    CHECK(!g.CanStep(AtX + 10, AtY + 8, 0, 1));
    CHECK(tlc::FindWay(g, {AtX + 3, AtY + 3}, {AtX + 10, AtY + 10}, true).empty());
    const auto town = Grid(Town(20, 14));
    const Position high{AtX + 8, AtY + 2}, low{AtX + 3, AtY + 15};
    CHECK(town.IsFree(low.x, low.y) && town.Area(high.x, high.y) == town.Area(low.x, low.y));
    for (const bool back : {true, false}) {
        for (const auto& [from, to] : {std::pair{high, low}, {low, high}}) {
            const auto way = tlc::FindWay(town, from, to, back);
            CHECK(way.size() > 10 && way.front().y == from.y && way.back().y == to.y);
            int up = 0;
            for (std::size_t i = 1; i < way.size(); ++i) {
                const int dx = way[i].x - way[i - 1].x, dy = way[i].y - way[i - 1].y;
                CHECK(town.CanStep(way[i - 1].x, way[i - 1].y, dx, dy) && (!back || dx == 0 || dy == 0));
                up += dx == 0 && dy < 0;
            }
            CHECK(back || up <= 4); // only where the stone leaves no choice
        }
    }
    CHECK(tlc::MakeWalkGrid({}, MakePlace({"."}).source, 3).cells.empty());
}

std::vector<tlc::WalkerSeed> People(int n) {
    std::vector<tlc::WalkerSeed> out;
    for (int i = 0; i < n; ++i)
        out.push_back({std::uint32_t(i), {AtX + 6 + i * 5 % 24, AtY + 4 + i % 3 * 7}, i % 2 == 0});
    return out;
}
bool SameWalk(const std::vector<tlc::Stroller>& a, const std::vector<tlc::Stroller>& b) {
    return std::ranges::equal(a, b, [](const auto& p, const auto& q) {
        return p.slot == q.slot && p.x == q.x && p.y == q.y && p.facing == q.facing && p.step == q.step;
    });
}

void TestWalk() {
    const auto grid = Grid(Town(34, 24));
    constexpr std::int64_t Long = 10 * 60 * 1000;
    for (const int n : {1, 12, 70}) {
        const auto who = People(n); // the first MaxWalkers of them walk
        tlc::Walkers ticked, once;
        ticked.Set(grid, who, {}, 7), once.Set(grid, who, {}, 7);
        CHECK(ticked.Size() == std::min<std::size_t>(std::size_t(n), tlc::MaxWalkers));
        std::map<std::uint32_t, tlc::Stroller> was;
        std::map<std::uint32_t, std::set<std::pair<int, int>>> seen;
        int wet = 0, piled = 0, jumps = 0, slides = 0, backs = 0;
        for (std::int64_t t = 0; t < Long; t += 16) {
            const auto now = ticked.Now();
            for (std::size_t i = 0; i < now.size(); ++i) {
                const auto& s = now[i];
                // Sand is half a cell lower: the cell under the feet, either way.
                const int x = int(std::floor(s.x)), y = int(std::floor(s.y)), above = int(std::floor(s.y - 0.5f));
                wet += !grid.IsFree(x, y) && !grid.IsFree(x, above);
                seen[s.slot].insert({x, y});
                for (std::size_t j = i + 1; j < now.size(); ++j)
                    piled += std::hypot(now[j].x - s.x, now[j].y - s.y) < 0.45f;
                backs += s.facing == tlc::Facing::Up && s.slot % 2 != 0;
                if (const auto old = was.find(s.slot); old != was.end()) {
                    const float dx = s.x - old->second.x, dy = s.y - old->second.y;
                    jumps += std::hypot(dx, dy) > 0.1f;
                    slides += s.step < 0 && old->second.step < 0 && std::hypot(dx, dy) > 1e-4f;
                }
                was[s.slot] = s;
            }
            ticked.Advance(16);
        }
        once.Advance((Long + 15) / 16 * 16);
        CHECK(wet == 0 && piled == 0 && jumps == 0 && slides == 0 && backs == 0);
        CHECK(SameWalk(ticked.Now(), once.Now()));
        for (const auto& [slot, cells] : seen)
            CHECK(cells.size() > 40); // they roam
        std::printf("walk: %d residents, %zu stroll, 10 minutes\n", n, ticked.Size());
    }
    // The feet: one whole walk for the distance it covers.
    tlc::Walkers one;
    const auto who = People(1);
    one.Set(grid, who, {1.2f, 0.7f}, 3);
    float along = 0;
    int pictures = 0, last = -1;
    for (int t = 0; t < 600'000; t += 4) {
        const auto a = one.Now()[0];
        one.Advance(4);
        const auto b = one.Now()[0];
        if (a.step >= 0 && b.step >= 0 && a.facing == b.facing && a.facing == tlc::Facing::Right && a.y == b.y) {
            along += b.x - a.x;
            pictures += b.step != a.step;
            CHECK(b.step == a.step || b.step == (a.step + 1) % tlc::FigureSheet::Steps);
        }
        last = b.step;
    }
    (void)last;
    CHECK(pictures > 50 && std::abs(along / float(pictures) - 1.2f / tlc::FigureSheet::Steps) < 0.012f);
    // Nowhere to walk, or a door too far: nobody, and the markers stay.
    tlc::Walkers none;
    none.Set(Grid({"~~~", "~~~"}), who, {}, 1);
    none.Advance(Long);
    CHECK(none.Size() == 0 && none.Now().empty() && !none.Has(0) && !none.Hold(0));
    none.Set({}, who, {}, 1);
    CHECK(none.Size() == 0);
    const std::vector<tlc::WalkerSeed> far{{4, {5, 5}, true}};
    none.Set(grid, far, {}, 1);
    CHECK(none.Size() == 0);
}

void TestHold() {
    const auto grid = Grid(Town(34, 24));
    const auto who = People(12);
    tlc::Walkers w;
    w.Set(grid, who, {}, 11);
    w.Advance(45'000);
    std::uint32_t slot = 99;
    for (int i = 0; slot == 99 && i < 1000; ++i, w.Advance(100))
        for (const auto& s : w.Now())
            if (s.step >= 0)
                slot = s.slot;
    const auto of = [&](std::uint32_t id) {
        for (const auto& s : w.Now())
            if (s.slot == id)
                return s;
        return tlc::Stroller{};
    };
    const auto before = of(slot);
    CHECK(w.Hold(slot) && w.Held() == slot && !w.Hold(1000) && w.Held() == slot);
    const auto held = of(slot);
    CHECK(held.x == before.x && held.y == before.y && held.step < 0 && held.facing == tlc::Facing::Down);
    w.Advance(30'000);
    const auto still = w.Now();
    for (const auto& s : still)
        CHECK(s.step < 0);
    w.Advance(60'000);
    CHECK(SameWalk(still, w.Now())); // nobody leaves under an open card
    w.Release();
    const auto after = of(slot);
    CHECK(!w.Held() && after.x == before.x && after.y == before.y && after.step == before.step); // goes on from there
    w.Advance(60'000);
    CHECK(!SameWalk(still, w.Now()));
    // A new save: those who stay do not move, the newcomer starts at home.
    const auto here = of(3);
    const std::vector<tlc::WalkerSeed> next{who[3], {50, {AtX + 12, AtY + 11}, true}};
    w.Set(grid, next, {}, 11);
    CHECK(w.Size() == 2 && of(3).x == here.x && of(3).y == here.y && w.Has(50) && !w.Has(4));
    w.Advance(60'000);
    CHECK(w.Size() == 2);
}

// Whatever the island and the hour: two diagonals never cross at the same time, and a newcomer does not
// appear on someone who stands before its door.
void TestApart() {
    const auto grid = Grid(Town(34, 24));
    int crossed = 0, covered = 0;
    for (std::uint64_t seed = 1; seed <= 40; ++seed) {
        auto who = People(12);
        for (auto& w : who)
            w.back = false; // all of them climb by the diagonals
        tlc::Walkers w;
        w.Set(grid, who, {}, seed);
        const auto near = [&](float least) {
            const auto now = w.Now();
            int n = 0;
            for (std::size_t i = 0; i < now.size(); ++i)
                for (std::size_t j = i + 1; j < now.size(); ++j)
                    n += std::hypot(now[i].x - now[j].x, now[i].y - now[j].y) < least;
            return n;
        };
        for (int t = 0; t < 120'000; t += 40, w.Advance(40))
            crossed += near(0.45f);
        // A new house before each of six who are there.
        std::vector<tlc::WalkerSeed> next(who.begin(), who.begin() + 6);
        const auto before = w.Now();
        const int close = near(0.95f);
        for (const auto& s : before)
            if (s.slot < 6 && next.size() < 12)
                next.push_back({100 + s.slot, {int(s.x), int(s.y) - 2}, true});
        w.Set(grid, next, {}, seed);
        covered += std::max(0, near(0.95f) - close);
    }
    CHECK(crossed == 0);
    CHECK(covered == 0);
}

void TestTouch() {
    // Cells of 20 pixels, figures of 3.2 cells: 64 pixels.
    const std::vector<tlc::Stroller> all{{1, 10, 10}, {2, 12, 10}};
    const auto at = [&](float x, float y) { return tlc::WalkerAt(all, x, y, 20, 3.2f); };
    CHECK(at(10, 8.4f) == 1u && at(12, 8.4f) == 2u && at(10.9f, 8.4f) == 1u && at(11.1f, 8.4f) == 2u);
    CHECK(at(7.7f, 8.4f) == 1u && !at(7.5f, 8.4f) && at(10, 10.7f) == 1u && !at(10, 10.9f) && !at(20, 20));
    // Refused on the Thor, 71 pixels from where the same resident was taken half a second later.
    const auto wide = [&](float x, float y) { return tlc::WalkerAt(all, x, y, 20, 3.2f, tlc::WideTouchPx); };
    CHECK(!at(10 - 71 / 20.f, 8.4f) && wide(10 - 71 / 20.f, 8.4f) == 1u && wide(12 + 71 / 20.f, 8.4f) == 2u && !wide(17, 8.4f) && !wide(5, 8.4f));
    CHECK(!tlc::WalkerAt({}, 1, 1, 20, 3) && !at(std::nanf(""), 1));
    // The marker of who strolls is not there any more; the house still is.
    tlc::Island island;
    tlc::Resident r{};
    r.house = Position{20, 20};
    island.residents = std::vector{r};
    CHECK(tlc::ResidentAt(island, 20.5f, 17.2f) && !tlc::ResidentAt(island, 20.5f, 17.2f, true, {true}));
    CHECK(tlc::ResidentAt(island, 20.5f, 20.5f, true, {true}));
}

// The clothes a resident arrives in: for every type, the icon, the texture and the header of the sheet are of one colour,
// better than with any two of them exchanged; and the table of the game names no other garment.
void TestTypeColors(const tlc::CatalogReader& read, const tlc::Catalog& catalog) {
    using Colour = std::array<double, 3>;
    const auto colour = [&](const std::string& path) -> std::optional<Colour> { // the median of the pixels that have one
        const auto file = read(path);
        const auto plain = file ? tlc::ZstdDecode(*file, std::size_t{64} << 20) : std::nullopt;
        const auto image = plain ? tlc::BntxImage(*plain, "", {EdenAstc, nullptr}) : std::nullopt;
        std::array<std::vector<int>, 3> v;
        for (std::size_t i = 0; image && i + 3 < image->pixels.size(); i += 4) {
            const auto* p = image->pixels.data() + i;
            if (p[3] > 250 && std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]}) > 20)
                for (std::size_t k = 0; k < 3; ++k)
                    v[k].push_back(p[k]);
        }
        if (v[0].empty())
            return std::nullopt;
        Colour out;
        for (std::size_t k = 0; k < 3; ++k) {
            std::ranges::nth_element(v[k], v[k].begin() + std::ptrdiff_t(v[k].size() / 2));
            out[k] = v[k][v[k].size() / 2];
        }
        return out;
    };
    constexpr std::array<Colour, 16> Sheet{{{255, 201, 121}, {255, 230, 45}, {255, 188, 56}, {255, 153, 71}, {255, 107, 148}, {237, 39, 46},
                                            {255, 81, 66}, {245, 63, 31}, {95, 204, 28}, {0, 178, 109}, {13, 92, 92}, {6, 127, 36},
                                            {78, 203, 245}, {26, 109, 255}, {51, 64, 255}, {107, 71, 255}}}; // docs/DESIGN_SYSTEM.md
    const auto* top = catalog.Find(tlc::Shelf::Cloth, tlc::Murmur3("ClothTopsTshirtLongDefault"));
    const auto* whole = catalog.Find(tlc::Shelf::Coordinate, tlc::Murmur3("Coordinate0000"));
    CHECK(top && whole && whole->pieces.size() == 4);
    if (!top || !whole)
        return;
    for (const auto& piece : whole->pieces)
        CHECK(tlc::TypeColorOf(piece.cloth, 9));
    std::vector<Colour> icons, textures;
    for (int p = 0; p < 16; ++p) {
        const auto of = *tlc::TypeColorOf(top->hash, std::uint8_t(p));
        char number[8];
        std::snprintf(number, sizeof number, "%02d", int(of.texture));
        const auto icon = colour(*tlc::IconPath(*top, of.icon)), texture = colour("Tex/ClothTopsTshirtLongTexDefault_Body_Alb." + std::string(number) + ".bntx.zs");
        CHECK(icon && texture && tlc::IconPath(*whole, of.icon) && read(*tlc::IconPath(*whole, of.icon)));
        icons.push_back(icon.value_or(Colour{})), textures.push_back(texture.value_or(Colour{}));
    }
    const auto paired = [](std::span<const Colour> a, std::span<const Colour> b) {
        const auto gap = [&](std::size_t i, std::size_t j) { return std::hypot(a[i][0] - b[j][0], a[i][1] - b[j][1], a[i][2] - b[j][2]); };
        for (std::size_t i = 0; i < 16; ++i)
            for (std::size_t j = 0; j < i; ++j)
                if (gap(i, j) + gap(j, i) <= gap(i, i) + gap(j, j))
                    return false;
        return true;
    };
    CHECK(paired(icons, textures) && paired(icons, Sheet) && paired(textures, Sheet));
    const auto table = read("RSDB/ClothModelParam.Product.100.rstbl.byml.zs"), cloth = read("RSDB/Cloth.Product.100.rstbl.byml.zs");
    const auto plain = table ? tlc::ZstdDecode(*table, std::size_t{64} << 20) : std::nullopt, names = cloth ? tlc::ZstdDecode(*cloth, std::size_t{64} << 20) : std::nullopt;
    const auto rows = plain ? tlc::Byml::Parse(*plain) : std::nullopt, all = names ? tlc::Byml::Parse(*names) : std::nullopt;
    CHECK(rows && all);
    std::vector<std::int64_t> flagged;
    for (std::size_t i = 0; rows && i < rows->Root().Size(); ++i)
        if (rows->Root().At(i).Get("IsEnableCharacterColor").Bool().value_or(false))
            flagged.push_back(rows->Root().At(i).Get("__RowId").Integer().value_or(0));
    int known = 0;
    for (std::size_t i = 0; all && i < all->Root().Size(); ++i) {
        const auto row = all->Root().At(i);
        const bool flag = std::ranges::find(flagged, row.Get("ModelHash").Integer().value_or(-1)) != flagged.end();
        const auto name = row.Get("__RowId").String();
        CHECK(name && flag == tlc::TypeColorOf(tlc::Murmur3(*name), 9).has_value());
        known += flag;
    }
    CHECK(known == 4);
}

void TestFigures(const char* save_dir, const char* romfs) {
    const std::filesystem::path root{romfs};
    const tlc::CatalogReader read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        std::ifstream in{root / path, std::ios::binary};
        return in ? std::optional{tlc::ByteVector{std::istreambuf_iterator<char>{in}, {}}} : std::nullopt;
    };
    const auto maker = tlc::FigureMaker::Load(read, {EdenAstc, nullptr});
    const auto catalog = tlc::Catalog::Load(read, "EUfr");
    CHECK(maker && catalog);
    if (!maker || !catalog)
        return;
    TestTypeColors(read, *catalog);
    const float side = maker->Stride(tlc::Facing::Right, 64), down = maker->Stride(tlc::Facing::Down, 64);
    CHECK(side > 10 && side < 60 && down > 5 && down < side);
    const auto load = [&](const char* name) { return tlc::SaveContainer::Parse(Slurp(std::filesystem::path{save_dir} / name)); };
    const auto player = load("Player.sav"), mii = load("Mii.sav"), map = load("Map.sav");
    if (!player || !mii || !map)
        return;
    const auto island = tlc::DecodeIsland(&*player, &*mii, &*map);
    const auto face = Portrait({84, 54, 40});
    int made = 0;
    for (const auto& r : island.residents.value_or(std::vector<tlc::Resident>{})) {
        CHECK(!maker->Make(r, *catalog, nullptr, 64));
        const auto sheet = maker->Make(r, *catalog, &face, 64);
        if (!sheet)
            continue;
        ++made;
        CHECK(sheet->walk.size() == (sheet->Back() ? 32u : 24u) && sheet->Bytes() <= (std::size_t{8} << 20) / tlc::MaxWalkers);
        for (const auto& p : sheet->walk) {
            CHECK(int(p.width) == sheet->width && int(p.height) == sheet->height);
            // Whole: nothing is cut by the border.
            int cut = 0;
            for (std::uint32_t x = 0; x < p.width; ++x)
                cut += p.rgba[x * 4 + 3] > 8;
            for (std::uint32_t y = 0; y < p.height; ++y)
                cut += p.rgba[y * p.width * 4 + 3] > 8 || p.rgba[(y * p.width + p.width - 1) * 4 + 3] > 8;
            CHECK(cut == 0);
        }
        const auto dark = maker->Make(r, *catalog, &face, 64, {0.25f, 0.25f, 0.25f});
        long bright = 0, dim = 0;
        for (std::size_t i = 0; dark && i < sheet->stand.rgba.size(); ++i)
            if (i % 4 != 3)
                bright += sheet->stand.rgba[i], dim += dark->stand.rgba[i];
        CHECK(dark && dim < bright * 7 / 10 && dim > 0);
        tlc::Resident bare = r;
        bare.outfit.reset();
        CHECK(!maker->Make(bare, *catalog, &face, 64)); // unknown clothes: no figure
    }
    CHECK(made > 0);
    std::printf("walk: %d figures of the save\n", made);
}

// ---- living_map.h: the figures on the widget of the map, and the visit --------------------------------

std::shared_ptr<tlc::living::Cast> CastOf(std::uint64_t island, std::uint32_t first_id, std::size_t pictures, std::uint32_t people = 2) {
    auto cast = std::make_shared<tlc::living::Cast>();
    cast->island = island;
    auto sheet = std::make_shared<tlc::FigureSheet>();
    sheet->walk.resize(pictures);
    sheet->width = tlc::living::FigureWidth, sheet->height = tlc::living::FigureHeight, sheet->foot = tlc::living::FigureFoot;
    for (std::uint32_t i = 0; i < people; ++i)
        cast->costumes.push_back({first_id + i, 7 + i, 1, sheet});
    return cast;
}
// [LIVE] What the game says from `from` to `to` (ms), 15 times a second: residents 7, 8... go to and fro, `people` of them, those of
// `home` indoors.
void Lead(tlc::living::Walk& walk, std::int64_t from, std::int64_t to, std::uint32_t people = 2, std::set<std::uint32_t> home = {}) {
    std::vector<tlc::live::Who> who;
    for (std::uint32_t i = 0; i < people; ++i)
        who.push_back({7 + i, u"x"});
    for (std::int64_t at = (from + 65) / 66 * 66; at < to; at += 66) {
        tlc::live::Reading reading;
        for (const auto& w : who) {
            const double turn = double(at) / 12000 * 6.2832 + w.slot;
            tlc::live::Spot s{tlc::live::Where::Outside, float(30 + (w.slot - 7) * 4 + 1.4 * std::cos(turn)), float(30 + 1.4 * std::sin(turn)),
                              float(-std::sin(turn)), float(std::cos(turn))};
            reading.spots.push_back(home.contains(w.slot) ? tlc::live::Spot{tlc::live::Where::Indoors} : s);
        }
        walk.Read(who, reading, at);
    }
}

void TestWindow() {
    using namespace tlc::living;
    const Window whole{};
    CHECK(whole.X(600) == 600 && whole.Y(0) == 0);
    const auto w = Window{3, 5000, -20}.Kept(); // never beyond the picture
    CHECK(std::abs(w.left - 800) < 1e-9 && w.top == Down(0) && std::abs(w.X(1200) - 1200) < 1e-9);
    const auto home = w.Home();
    CHECK(home[0] == 3 && std::abs(home[1] - 1000. / 1200) < 1e-9 && std::abs(home[2] - tlc::MapV(0) - 1. / 6) < 1e-9);
    CHECK(w.Near({3, 800.5, w.top}) && !w.Near({3, 801, w.top}) && !w.Near({2, 800, w.top}));
    // Their size on the map, whatever its zoom, is that of their picture: FigurePx at zoom 2.
    CHECK(FigureCells * tlc::MapCellPx == FigurePx);
}

void TestWalkOnScreen() {
    using namespace tlc::living;
    Walk walk;
    std::vector<std::string> ahead;
    std::set<std::string> there; // at the host, which keeps everything
    const auto send = [&](std::int64_t at) { // how many are asked for that it does not have
        ahead.clear();
        walk.Ahead(ahead, Walk::MostAhead);
        CHECK(ahead.size() <= Walk::MostAhead);
        std::size_t fresh = 0;
        for (const auto& key : ahead) {
            std::shared_ptr<const Cast> keep;
            CHECK(walk.PictureOf(key, keep) != nullptr);
            if (there.insert(key).second)
                walk.Sent(key, at), ++fresh;
        }
        return fresh;
    };
    CHECK(walk.Number() == 0 && send(0) == 0 && walk.Missing().empty());
    for (const std::size_t pictures : {24u, 32u}) { // with and without a back: all of them are asked for
        walk.Clear();
        walk.Offer(CastOf(5, pictures == 24 ? 1 : 3, pictures));
        std::size_t sent = 0;
        while (const auto n = send(100)) {
            walk.Step(1000, 50);
            CHECK((sent += n) <= 2 * (pictures + 1));
            CHECK(walk.Number() == 0 || sent == 2 * (pictures + 1)); // not before the last one
        }
        CHECK(sent == 2 * (pictures + 1));
    }
    walk.Clear();
    auto first = CastOf(5, 5, 24);
    Lead(walk, 0, 140);
    walk.Step(140, 50);
    CHECK((walk.Missing() == std::vector<std::uint32_t>{7, 8})); // outside, and nothing to show them with
    walk.Offer(first);
    CHECK(walk.Missing().empty());
    while (send(100))
        ;
    const auto none = walk.Number();
    walk.Step(120, 50);
    CHECK(walk.Number() == none); // the host has not shown them yet
    walk.Step(150, 50);
    const auto number = walk.Number();
    CHECK(number != none && !walk.On()); // the map without their markers is asked for
    CHECK((walk.Out(number) == std::vector<std::uint32_t>{7, 8}) && walk.Out(99).empty() && walk.Out(0).empty());
    std::vector<Shown> shown;
    walk.Figures({}, shown);
    CHECK(shown.empty());
    walk.MapHere(number + 1);
    CHECK(!walk.On());
    walk.MapHere(number);
    CHECK(walk.On() == first.get() && walk.OnNumber() == number && walk.Now().size() == 2);
    Lead(walk, 140, 3000);
    walk.Step(3000, 50);
    walk.Advance(3000);
    walk.Figures({}, shown);
    CHECK(walk.Number() == number && shown.size() == 2 && shown[0].y <= shown[1].y); // north first
    const auto* one = walk.Find(7);
    CHECK(one != nullptr);
    if (!one)
        return;
    // A tap on the body at any zoom, a little beside, and far from it; nobody outside of the frame.
    for (const double zoom : {1., 2., 3.}) {
        const auto w = Window{zoom, one->x * CellPx - 200, Down(one->y) - 130}.Kept();
        const double x = w.X(one->x * CellPx), y = w.Y(Down(one->y));
        CHECK(walk.At(w, x, y - 16 * zoom) == 7u && walk.At(w, x + 18, y - 16 * zoom) == 7u);
        CHECK(!walk.At(w, x - 80, y + 90) && !walk.At(w, -5, y));
    }
    walk.Figures(Window{3, 700, 500}.Kept(), shown); // both are elsewhere
    CHECK(shown.empty());
    CHECK(std::abs(Walk::BubbleScale(3) * BubbleSide * tlc::GameArt::MarkBlob / 1000 - 52) < 0.1);
    // The balloon goes up and comes back in its loop.
    const auto lift = [](int frame) { return tlc::motion::At(tlc::thoughts::Float, frame); };
    const tlc::MarkerSpot home{60, 40, 2.9f, 2.3f};
    CHECK(Walk::BubbleAt({}, home, lift(80))->second < Walk::BubbleAt({}, home, lift(0))->second && lift(160) == lift(0));
    // Beside their home's marker, while it is in the frame; over the head of who is outside.
    const auto over = Walk::BubbleAt({}, home, 0), head = Walk::BubbleAt({}, HeadOf(*one), 0);
    CHECK(over && over->first > home.x * CellPx && over->second < Down(home.y));
    CHECK(head && std::abs(head->first - one->x * CellPx) < 20 && head->second < Down(one->y - 2));
    CHECK(!Walk::BubbleAt(Window{3, 0, 0}.Kept(), home, 0));

    // The same people in another light: the map is the same, and no moment is without them.
    const auto before = walk.Now();
    const auto next = CastOf(5, 7, 24);
    walk.Offer(next);
    CHECK(walk.Changing() && walk.On() == first.get());
    while (send(3000))
        ;
    walk.Step(3060, 50);
    CHECK(!walk.Changing() && walk.On() == first.get() && walk.Number() == number);
    walk.MapHere(number);
    CHECK(walk.On() == next.get() && walk.Now().size() == 2 && std::abs(walk.Find(7)->x - before[before[0].slot == 7 ? 0 : 1].x) < 0.1f);
    // Back on the page, the host having forgotten everything: they are where they are but nobody takes a step, until each
    // picture was asked for and the one behind them was sent. A part that has no answer is asked for behind another name.
    walk.Again();
    there.clear();
    CHECK(!walk.Ready());
    std::int64_t at = 3100;
    std::set<std::string> first_names, second_names;
    for (auto* names : {&first_names, &second_names}) {
        walk.Step(at, 50);
        ahead.clear();
        walk.Ahead(ahead, Walk::MostAhead);
        names->insert(ahead.begin(), ahead.end());
        at += 1100;
    }
    CHECK(first_names.size() == second_names.size() && first_names != second_names);
    for (int i = 0; i < 20 && !walk.Ready(); ++i, at += 60) {
        Lead(walk, at, at + 60);
        walk.Step(at, 50);
        send(at);
        if (walk.Ready())
            break;
        walk.Advance(at);
        walk.Figures({}, shown);
        for (const auto& s : shown)
            CHECK(s.key.ends_with(":24"));
    }
    CHECK(walk.Ready() && std::ranges::count_if(there, [](const auto& k) { return k.starts_with(FigurePrefix); }) == 50);
    // Then all of them in turn, for ever, each part long enough for a host that looks now and then; the bubbles with them.
    const std::vector<std::string> bubbles(40, "bubble");
    std::map<std::string, int> asked;
    for (int i = 0; i < 6; ++i, at += 250) {
        walk.Step(at, 50);
        ahead.clear();
        walk.Ahead(ahead, Walk::FewAhead, bubbles);
        for (const auto& key : ahead)
            ++asked[key];
        auto same = ahead;
        walk.Step(at + 200, 50);
        ahead.clear();
        walk.Ahead(ahead, Walk::FewAhead, bubbles);
        CHECK(same == ahead);
    }
    CHECK(asked.size() == 51 && asked["bubble"] == 120 && std::ranges::all_of(asked, [](const auto& a) { return a.second >= 3; }));
    // One goes in: its marker is asked for; the figure leaves at once, the marker comes with the map. The other one walks on.
    // Then out again: the figure waits for the map without its marker.
    Lead(walk, at, at + 400);
    walk.Step(at += 400, 50), walk.Advance(at);
    CHECK(walk.Now().size() == 2 && walk.Number() == walk.OnNumber());
    Lead(walk, at, at + 200, 2, {8});
    walk.Step(at += 200, 50), walk.Advance(at);
    const auto alone = walk.Number();
    CHECK(alone != number && walk.OnNumber() == number && (walk.Out(alone) == std::vector<std::uint32_t>{7}) && walk.Now().size() == 1);
    walk.MapHere(number); // still the other map
    CHECK(walk.OnNumber() == number);
    walk.MapHere(alone);
    CHECK(walk.OnNumber() == alone && walk.Find(7) && !walk.Find(8));
    Lead(walk, at, at + 200);
    walk.Step(at += 200, 50), walk.Advance(at);
    CHECK(walk.Number() != alone && walk.Now().size() == 1);
    walk.MapHere(walk.Number());
    CHECK(walk.Now().size() == 2);
    // The readings stop: where they were for a moment, then nobody is outside, and all the markers come back.
    walk.Step(at += 1500, 50), walk.Advance(at);
    CHECK(walk.Now().size() == 2 && std::ranges::all_of(walk.Now(), [](const auto& s) { return s.step == -1; }));
    walk.Step(at += 1000, 50), walk.Advance(at);
    walk.MapHere(walk.Number());
    CHECK(walk.On() && walk.Now().empty() && walk.Out(walk.OnNumber()).empty());
    // Another island: nobody of the first one stays.
    walk.Offer(CastOf(6, 9, 24));
    CHECK(!walk.On() && walk.Now().empty());
    std::shared_ptr<const Cast> keep;
    for (const char* bad : {"module:tlc:walker:", "module:tlc:walker:9", "module:tlc:walker:9:", "module:tlc:walker:9:25", "module:tlc:walker:9:1x",
                            "module:tlc:walker:-1:2", "module:tlc:walker:99999999999:2", "module:tlc:edge:1"})
        CHECK(!walk.PictureOf(bad, keep));
}

// The pictures of the second screen as the host handles them, read in eden-duo (mod_redraw.cpp, mod_module_services.cpp):
// it looks at what is published one tick in two, hands the drawing to a thread that only keeps the last state when it is
// late, draws again only what changed (all of it when a picture has just come), counts a picture as used only when it is
// drawn, asks for a missing one then, 128 waiting at most, at most four come in per tick, and it forgets the least
// recently drawn beyond 64 MiB. A missing picture without src_hold is an empty place: that is a blink.
struct SecondScreen {
    static constexpr std::size_t Budget = std::size_t{64} << 20, MostPending = 128;
    struct Job {
        std::vector<tlc::living::Shown> figures;
        std::vector<std::string> ahead, other;
        std::size_t from = 0, to = 0; // of `ahead`: what is drawn again
        bool all = false;
    };
    std::map<std::string, std::pair<std::size_t, int>> cache; // bytes, the last tick it was drawn
    std::deque<std::string> queue, done;
    std::set<std::string> pending;
    std::optional<Job> waiting;
    std::vector<tlc::living::Shown> figures;
    std::vector<std::string> ahead;
    std::map<std::uint32_t, bool> seen; // by resident: there on the screen
    std::size_t bytes = 0;
    int tick = 0, late = 1, free_at = 0, blinks = 0, again = 0;
    bool landed = true;
    std::set<std::string> loaded;

    static std::size_t Size(const std::string& key) {
        return key.starts_with(tlc::living::FigurePrefix) ? 46 * 73 * 4 : key.starts_with("map") ? std::size_t{15} << 20 : std::size_t{1} << 20;
    }
    bool Draw(const std::string& key) {
        if (const auto it = cache.find(key); it != cache.end())
            return it->second.second = tick, true;
        if (pending.size() < MostPending && pending.insert(key).second)
            queue.push_back(key);
        return false;
    }
    // The start of a tick: what was made comes in.
    void Drain() {
        ++tick;
        landed |= !done.empty();
        for (; !done.empty(); done.pop_front()) {
            const auto size = Size(done.front());
            while (bytes + size > Budget && !cache.empty()) {
                const auto old = std::ranges::min_element(cache, {}, [](const auto& c) { return c.second.second; });
                bytes -= old->second.first;
                cache.erase(old);
            }
            cache[done.front()] = {size, tick};
            bytes += size;
            pending.erase(done.front());
        }
    }
    // Its end: `what` was published.
    void Look(const Job& what, const std::function<void(const std::string&)>& load) {
        if (tick % 2 == 0) {
            Job job = what;
            job.all = std::exchange(landed, false);
            const std::size_t most = std::max(ahead.size(), job.ahead.size());
            job.from = most;
            for (std::size_t i = 0; i < most; ++i)
                if (ahead.size() != job.ahead.size() || ahead[i] != job.ahead[i])
                    job.from = std::min(job.from, i), job.to = i + 1;
            ahead = job.ahead;
            if (waiting) // the thread did not take the last one: what it would have drawn again, in the new state
                job.all |= waiting->all, job.from = std::min(job.from, waiting->from), job.to = std::max(job.to, waiting->to);
            waiting = std::move(job);
        }
        if (waiting && tick >= free_at) {
            const auto job = *std::exchange(waiting, std::nullopt);
            free_at = tick + late;
            if (job.all)
                for (const auto& key : job.other)
                    Draw(key);
            std::map<std::uint32_t, bool> now;
            for (const auto& f : job.figures) {
                const bool here = Draw(f.key);
                const auto was = seen.find(f.slot);
                blinks += !here && was != seen.end() && was->second;
                now[f.slot] = here;
            }
            seen = std::move(now);
            for (std::size_t i = job.all ? 0 : job.from; i < (job.all ? job.ahead.size() : std::min(job.to, job.ahead.size())); ++i)
                Draw(job.ahead[i]);
        }
        while (done.size() < 4 && !queue.empty()) {
            again += !loaded.insert(queue.front()).second;
            load(queue.front());
            done.push_back(queue.front());
            queue.pop_front();
        }
    }
};

// Ten minutes and more of the residents on the map, as the player's session went: other pages that send their own pictures,
// and a new map now and then. Nobody is ever missing from the screen once there.
void TestNoBlink() {
    using namespace tlc::living;
    for (const int late : {1, 3, 5})
        for (const std::uint32_t people : {6u, 12u}) {
            SecondScreen host;
            host.late = late;
            Walk walk;
            walk.Offer(CastOf(5, 1, 32, people));
            std::int64_t walked = 0, stood = 0, longest = 0;
            int maps = 0, pages = 0, arrivals = 0;
            bool was_here = false;
            const auto ms = [&] { return std::int64_t(host.tick) * 50 / 3; };
            for (std::int64_t second = 0; second < 780;) {
                host.Drain();
                second = ms() / 1000;
                // 100 s on the map, then 20 s elsewhere; two visits in three send more than the host keeps.
                const bool here = second % 120 < 100;
                if (here)
                    Lead(walk, ms() - 17, ms(), people);
                walk.Step(ms(), 50);
                walk.MapHere(walk.Number());
                SecondScreen::Job job;
                if (here) {
                    if (!was_here)
                        walk.Again(), host.landed = true, host.seen.clear(), stood = 0, ++arrivals;
                    const auto before = walk.Now();
                    walk.Advance(ms());
                    maps = int(second / 25); // the map drawn again: 15 MiB
                    job.other = {"map" + std::to_string(maps)};
                    walk.Ahead(job.ahead, walk.Ready() && host.pending.empty() ? Walk::FewAhead : Walk::MostAhead); // PublishWalk: crowded
                    walk.Figures({}, job.figures);
                    const bool moved = was_here && walk.On() && !SameWalk(before, walk.Now());
                    walked += moved;
                    if (walk.On() && arrivals > 1)
                        longest = std::max(longest, stood = moved ? -1'000'000 : stood + 17);
                } else {
                    host.landed |= was_here || second % 5 == 0;
                    if (second / 120 % 3 != 2)
                        for (int i = 0; i < 20; ++i) // 20 MiB on the page, others every 5 s: lists, shops
                            job.other.push_back("page" + std::to_string(second / 5) + "." + std::to_string(i));
                    ++pages;
                }
                was_here = here;
                host.Look(job, [&](const std::string& key) { walk.Sent(key, ms()); });
            }
            std::printf("walk: %u residents, drawing %d ticks late: %d blinks in 13 minutes, %d pictures sent again, %.1f s standing at most on arrival\n",
                        people, late, host.blinks, host.again, double(longest) / 1000);
            CHECK(walk.On() && walked > 20000 && pages > 0);
            CHECK(host.blinks == 0);
        }
}

// From the map into a shop and back every few seconds: the pictures of the next page come while the map is there, and
// with the ones the map itself keeps in use, they fill the host. What was not drawn lately goes first.
void TestNoBlinkInAHurry() {
    using namespace tlc::living;
    for (const int late : {1, 3}) {
        SecondScreen host;
        host.late = late;
        Walk walk;
        walk.Offer(CastOf(5, 1, 32, 6));
        const std::vector<std::string> bubbles = [] {
            std::vector<std::string> out;
            for (int i = 0; i < 48; ++i)
                out.push_back(std::string(FigurePrefix) + "900:" + std::to_string(i));
            return out;
        }();
        const auto ms = [&] { return std::int64_t(host.tick) * 50 / 3; };
        bool was_here = false;
        while (ms() < 300'000) {
            host.Drain();
            const auto at = ms() % 3000, round = ms() / 3000;
            const bool here = at < 2000;
            Lead(walk, ms() - 17, ms(), 6);
            walk.Step(ms(), 50);
            walk.MapHere(walk.Number());
            SecondScreen::Job job;
            for (int i = 0; i < 30; ++i) // the frame, the wave...
                job.other.push_back("kept" + std::to_string(i));
            if (here) {
                job.other.push_back("map");
                if (!was_here)
                    walk.Again(), host.landed = true, host.seen.clear();
                walk.Advance(ms());
                const bool next = at > 1000;
                walk.Ahead(job.ahead, walk.Ready() && host.pending.empty() && !next ? Walk::FewAhead : Walk::MostAhead, bubbles);
                walk.Figures({}, job.figures);
            }
            host.landed |= here != was_here;
            if (at > 1000)
                for (int i = 0; i < 16; ++i)
                    job.other.push_back("shop" + std::to_string(round % 7) + "." + std::to_string(i)), host.landed |= at < 1050;
            was_here = here;
            host.Look(job, [&](const std::string& key) { walk.Sent(key, ms()); });
        }
        std::printf("walk: in a hurry, drawing %d ticks late: %d blinks in 5 minutes\n", late, host.blinks);
        CHECK(walk.On() && host.blinks == 0);
    }
}

void TestHomeTouch() {
    using namespace tlc::living;
    // Two houses side by side, a shared one whose second resident has something to say, and nobody.
    const std::vector<std::optional<tlc::MarkerSpot>> homes{tlc::MarkerSpot{60, 40, 2.9f, 2.3f}, tlc::MarkerSpot{63, 40, 2.9f, 2.3f},
                                                            tlc::MarkerSpot{30, 40, 2.9f, 2.3f}, tlc::MarkerSpot{30, 40, 2.9f, 2.3f}, std::nullopt};
    const std::vector<bool> bubbles{true, false, false, true, true};
    for (const double zoom : {1., 2., 3.}) {
        const auto w = Window{zoom, 250, 300}.Kept();
        const auto at = [&](double x, double y) {
            const auto hit = HomeAt(w, homes, bubbles, x, y, 8);
            return hit ? std::optional{hit->resident} : std::nullopt;
        };
        const double x = w.X(600), y = w.Y(400);
        CHECK(at(x, y) == 0u && at(w.X(630), y) == 1u && at(w.X(300), y) == 2u);
        const auto first = Walk::BubbleAt(w, *homes[0], 0), shared = Walk::BubbleAt(w, *homes[3], 0);
        CHECK(first && shared);
        if (first && shared)
            CHECK(at(first->first, first->second) == 0u && at(shared->first, shared->second) == 3u);
        CHECK(at(x - 14.5 * zoom - 7, y) == 0u && !at(x - 14.5 * zoom - 9, y));
        CHECK(!at(x, y + 11.5 * zoom + 9) && !at(x, 790)); // the house below is not its marker
    }
    CHECK(!HomeAt({}, homes, {}, -1, 400, 8) && !HomeAt({}, {}, {}, 600, 400, 8) && HomeAt({}, homes, {}, 600, 400, 8));
}

void TestVisit() {
    using namespace tlc::living;
    const auto us = [](int frame) { return tlc::motion::FrameStart(frame) + 1; };
    const Window home = Window{2, 300, 170}.Kept();
    Visit visit;
    CHECK(!visit.On() && !visit.Step(home, 0));
    visit.To(7, 80, 45, home, us(0));
    Window w = home;
    double last_x = home.X(800), last_y = home.Y(Down(45));
    for (int f = 0; f <= 20; ++f) { // a home at each frame, straight to its place
        const auto to = visit.Step(w, us(f));
        CHECK(to.has_value());
        if (!to)
            return;
        w = *to;
        const double x = w.X(800), y = w.Y(Down(45));
        CHECK(std::abs(x - last_x) < 120 && std::abs(y - last_y) < 120);
        const double across = (x - home.X(800)) * (ArriveY - home.Y(Down(45))) - (y - home.Y(Down(45))) * (ArriveX - home.X(800));
        CHECK(std::abs(across) < 400); // a pixel beside the line
        last_x = x, last_y = y;
    }
    CHECK(w.zoom == 3 && std::abs(w.X(800) - ArriveX) < 1e-6 && std::abs(w.Y(Down(45)) - ArriveY) < 1e-6);
    CHECK(visit.Arrived() && !visit.Right());
    // At rest nothing is told; the host shows it one tick late and that is no finger.
    CHECK(!visit.Step(home, us(21)) && !visit.Step(w, us(22)) && !visit.Dragged());
    for (int f = 23; f < 30; ++f)
        CHECK(!visit.Step(w, us(f)));
    CHECK(!visit.Dragged());
    // The sheet, then back: told once where it was.
    visit.Hidden();
    const auto again = visit.Step(home, us(40));
    CHECK(again && again->Near(w) && !visit.Step(w, us(41)) && visit.On());
    // Another one from there, then beside: the map goes back to the first view.
    visit.To(8, 60, 40, w, us(50));
    (void)visit.Step(w, us(90));
    CHECK(visit.Slot() == 8u);
    visit.Back(w, us(100));
    CHECK(!visit.On() && visit.Gliding());
    const auto end = visit.Step(w, us(120));
    CHECK(end && end->Near(home) && !visit.Gliding() && !visit.Step(home, us(121)));
    // Someone else while the map glides back: the player's own view is still the one to return to.
    visit.To(7, 80, 45, home, us(130));
    w = *visit.Step(home, us(160));
    visit.Back(w, us(161));
    const auto half = *visit.Step(w, us(169));
    CHECK(!half.Near(home) && !half.Near(w));
    visit.To(8, 60, 40, half, us(170));
    w = *visit.Step(half, us(195));
    visit.Back(w, us(196));
    CHECK(visit.Step(w, us(220))->Near(home) && !visit.Gliding());
    // [LIVE] They walk on: the map goes after them, then back where the player had it.
    visit.To(7, 80, 45, home, us(200));
    w = *visit.Step(home, us(230));
    visit.Follow(84, 47, w, us(231));
    CHECK(visit.Gliding() && visit.Slot() == 7u);
    w = *visit.Step(w, us(260));
    CHECK(visit.Arrived() && std::abs(w.X(840) - ArriveX) < 1e-6 && std::abs(w.Y(Down(47)) - ArriveY) < 1e-6 && !visit.Dragged());
    visit.Back(w, us(261));
    CHECK(visit.Step(w, us(290))->Near(home));
    visit.Follow(10, 10, w, us(291)); // of nobody
    CHECK(!visit.Gliding());
    // A finger moves the map: it stays there.
    visit.To(7, 80, 45, home, us(200));
    w = *visit.Step(home, us(230));
    for (int f = 231; f < 236; ++f)
        (void)visit.Step(w, us(f));
    auto moved = w;
    moved.left += 10;
    (void)visit.Step(moved, us(236));
    CHECK(visit.Dragged());
    visit.Stay();
    CHECK(!visit.On() && !visit.Step(moved, us(237)));
    // Another tab: the first view is told when the page is back.
    visit.To(7, 80, 45, home, us(300));
    (void)visit.Step(home, us(305));
    visit.Leave();
    visit.Hidden();
    const auto back = visit.Step(w, us(400));
    CHECK(!visit.On() && back && back->Near(home) && !visit.Step(home, us(401)));
    // Near a coast the map cannot go so far: the resident is seen all the same, and the card is on the other side.
    for (const auto& [x, y] : {std::pair{1., 4.}, {119., 79.}, {30., 78.}, {50., 3.}, {119., 3.}}) {
        Visit edge;
        edge.To(1, x, y, home, us(0));
        const auto to = edge.Step(home, us(30));
        CHECK(to.has_value());
        if (!to)
            continue;
        const double at = to->X(x * CellPx), card = 14 + (edge.Right() ? CardSide : 0); // of the widget
        CHECK(at >= 0 && at <= Width && to->Y(Down(y)) <= Height);
        CHECK(at + FigureWidth * 0.75 <= card + 11 || at - FigureWidth * 0.75 >= card + 579); // beside the paper of the card
    }
}

void TestChoose() {
    using namespace tlc::living;
    std::vector<tlc::Resident> residents(20);
    const tlc::Picture face{};
    std::vector<Candidate> all;
    for (std::uint32_t i = 0; i < residents.size(); ++i) {
        auto& r = residents[i];
        r.slot = 100 + i;
        r.house = tlc::Position{int(i), 1};
        r.outfit.emplace();
        all.push_back({&r, &face, i, true});
    }
    residents[0].house.reset();  // no house,
    all[1].portrait = nullptr;   // never seen,
    residents[2].outfit.reset(); // unknown clothes: the marker stays
    const auto first = Choose(all, {});
    CHECK(first.size() == 12 && first.front() == 3 && first.back() == 14);
    std::vector<std::uint32_t> before;
    for (const auto i : first)
        before.push_back(residents[i].slot);
    CHECK(Choose(all, before) == first); // nobody is replaced without a reason
    all[18].out = false;
    CHECK(Choose(all, before) == first); // at home: no figure to draw
    all[5].out = false;                // went in: another one walks
    const auto next = Choose(all, before);
    CHECK(next.size() == 12 && next.back() == 15 && std::ranges::find(next, 5u) == next.end());
    for (auto& c : all)
        c.out = false;
    CHECK(Choose(all, before) == first); // all at home: those who are ready stay so
    all[19].out = true;
    CHECK(Choose(all, before).back() == 19 && Choose(all, before).size() == 12); // the only one who can walk
    all[19].out = false;
    residents[3].house.reset(); // gone: the only place to fill
    const auto after = Choose(all, before);
    CHECK(after.size() == 12 && after.front() == 4 && after.back() == 15);
    CHECK(Choose({}, before).empty());
}

} // namespace walk_test

void TestWalk(const char* save_dir, const char* romfs) {
    walk_test::TestAnimation();
    walk_test::TestHead();
    walk_test::TestGrid();
    walk_test::TestWalk();
    walk_test::TestHold();
    walk_test::TestApart();
    walk_test::TestTouch();
    walk_test::TestWindow();
    walk_test::TestWalkOnScreen();
    walk_test::TestNoBlink();
    walk_test::TestNoBlinkInAHurry();
    walk_test::TestHomeTouch();
    walk_test::TestVisit();
    walk_test::TestChoose();
    if (save_dir && romfs)
        walk_test::TestFigures(save_dir, romfs);
}
