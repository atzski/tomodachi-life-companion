// SPDX-License-Identifier: GPL-3.0-or-later
// The page "batir" (src/build_*), in front of a game of our own: its editor takes the keys the pad's driver holds down, and
// shows what it does in pictures that come half a second apart. [BUILD] owns this file.

namespace build_test {

using tlc::BuildArt;
using tlc::BuildPage;
using tlc::BuildTool;
using tlc::DrawerThing;
using tlc::EditMode;
using tlc::EditReading;
using tlc::EditShelf;
using tlc::EditSight;
using tlc::Screen;
namespace pad = tlc::pad;
using pad::Key;
using tlc::hand::Errand;
using tlc::hand::Result;

constexpr std::int64_t Tick = 16'667;

// The game's island editor, as the captures and a film of the console show it.
struct Game {
    struct Tile {
        std::uint32_t key;
        int count;
    };
    std::array<std::vector<Tile>, tlc::EditShelfCount> shelves;
    std::array<bool, tlc::EditShelfCount> open{true, true, true, true, false, true, true, false};
    EditMode mode = EditMode::Root;
    int shelf = 0, at = 0; // kept when the drawer closes
    bool shop_focus = false, moved = false, house = false, can_place = true;
    Tile hand{};
    int busy = 0;            // ticks of an animation: no key is taken, nothing is recognised
    int slow = 18;           // of one
    Key down{};
    bool held = false;
    std::vector<Key> keys;   // all that went down
    int bought = 0, shops = 0, placed = 0, walked = 0;
    bool drops = false; // A puts it down and leaves nothing in hand, as the real game

    std::vector<Tile>& Tiles() { return shelves[std::size_t(shelf)]; }
    void Enter(int to) {
        shelf = to;
        at = std::clamp(at, 0, std::max(0, int(Tiles().size()) - 1));
        shop_focus = Tiles().empty();
    }
    void Press(Key k) {
        keys.push_back(k);
        if (busy)
            return; // lost
        switch (mode) {
        case EditMode::Root:
            if (k == Key::X)
                mode = EditMode::Drawer, busy = slow, Enter(shelf);
            break;
        case EditMode::Drawer: {
            const int n = int(Tiles().size());
            if (k == Key::X)
                ++shops;
            if (k == Key::B)
                mode = EditMode::Root, busy = slow;
            if (k == Key::L || k == Key::R) {
                int to = shelf;
                do
                    to = (to + (k == Key::R ? 1 : 7)) % 8;
                while (!open[std::size_t(to)]);
                at = 0;
                Enter(to);
            }
            if (k == Key::Down && n)
                shop_focus = false;
            if (k == Key::Left && !shop_focus)
                at = std::max(0, at - 1);
            if (k == Key::Right && !shop_focus)
                at = std::min(n - 1, at + 1);
            if (k == Key::A) {
                if (shop_focus || !n || Tiles()[std::size_t(at)].count <= 0)
                    ++bought;
                else if (shelf < 4)
                    mode = EditMode::Hand, busy = slow, moved = false, hand = Tiles()[std::size_t(at)];
                else
                    mode = EditMode::Brush, busy = slow;
            }
            break;
        }
        case EditMode::Hand:
            if (k == Key::B)
                mode = moved ? EditMode::Root : EditMode::Drawer, busy = slow;
            if (k == Key::A && can_place && drops)
                ++placed, --hand.count, mode = EditMode::Root, busy = slow;
            else if (k == Key::A && can_place)
                ++placed;
            if (k == Key::ZR && !moved)
                mode = EditMode::Dropper;
            if (k == Key::Y && moved)
                mode = EditMode::Root, busy = slow;
            break;
        case EditMode::Dropper:
            if (k == Key::B || k == Key::ZR)
                mode = EditMode::Hand;
            break;
        case EditMode::Brush:
            if (k == Key::B)
                mode = EditMode::Drawer, busy = slow;
            break;
        default: break;
        }
    }
    void Step(std::optional<Key> now) {
        if (now && (!held || down != *now))
            Press(*now);
        held = now.has_value();
        if (now)
            down = *now, walked += *now >= Key::Up;
        busy = std::max(0, busy - 1);
    }
    EditSight Sight() const {
        EditSight s;
        if (busy)
            return s;
        s.mode = mode;
        if (mode == EditMode::Root)
            s.above = true, s.undo = placed > 0;
        if (mode == EditMode::Drawer) {
            s.shelf = shelf, s.open = open;
            const auto& tiles = shelves[std::size_t(shelf)];
            if (!shop_focus && !tiles.empty())
                s.slot = at % tlc::DrawerSlots, s.owned = tiles[std::size_t(at)].count > 0, s.buy = !s.owned;
        }
        if (mode == EditMode::Hand)
            s.turn = true, s.moved = moved, s.dropper = !moved, s.place = can_place, s.put_away = (moved && !house) || placed > 0, s.house = house;
        if (mode == EditMode::Dropper)
            s.dropper = true;
        return s;
    }
    std::optional<std::uint32_t> Named() const {
        if (busy)
            return std::nullopt;
        if (mode == EditMode::Hand || mode == EditMode::Dropper)
            return hand.key;
        const auto& tiles = shelves[std::size_t(shelf)];
        return mode == EditMode::Drawer && !shop_focus && !tiles.empty() ? std::optional{tiles[std::size_t(at)].key} : std::nullopt;
    }
    int Count(Key k) const { return int(std::ranges::count(keys, k)); }
};

// ---- The errand alone: no file of the game ---------------------------------------------------------------------

struct Run {
    Game game;
    pad::Driver pad;
    std::vector<DrawerThing> table;
    std::set<std::uint32_t> strange, known; // names that cannot be read; that were read already
    std::int64_t now = 1'000'000;
    pad::Picture picture;
    EditReading reading;
    std::shared_ptr<Errand> errand;
    Screen screen = Screen::Building; // what its picture is taken for, when it is not an animation
    bool late = true;                 // a new name is known a little after its picture

    void Look() {
        picture = {game.busy ? Screen::Unknown : screen, picture.sample + 1, now};
        reading = {};
        reading.sight = game.Sight();
        reading.sample = picture.sample;
        if (const auto n = game.Named()) {
            reading.name = late && !known.contains(*n) ? EditReading::Name::Pending : EditReading::Name::Known;
            reading.key = *n;
            if (strange.contains(*n))
                reading.name = EditReading::Name::Strange;
        }
    }
    void Step(int i) {
        now += Tick;
        if (i % 32 == 0)
            Look();
        if (i % 32 == 6 && reading.name == EditReading::Name::Pending)
            reading.name = EditReading::Name::Known, known.insert(reading.key);
        pad.Step(now, picture);
        game.Step(pad.Down());
    }
    bool Start(std::uint32_t key) {
        errand = std::make_shared<Errand>();
        errand->target = key;
        errand->things = table;
        errand->read = [this] { return reading; };
        return pad.Start(pad::Owner::Build, now, now, Errand::Steps(errand));
    }
    Result Go(std::uint32_t key, int most = 60 * 25) {
        CHECK(Start(key));
        int i = 0;
        for (; i < most && pad.Busy(); ++i)
            Step(i);
        CHECK(!pad.Busy());
        for (int k = 0; k < 5; ++k)
            Step(1);
        CHECK(!pad.Down());
        // Whatever happens: nothing bought, the shop never opened.
        CHECK(game.bought == 0 && game.shops == 0);
        return errand->result;
    }
};
// Things 100 to 139 in the first drawer and 200 to 211 in the second, 300 to 304, 400 to 405; `sort` in their order.
Run Full() {
    Run r;
    const auto fill = [&](int shelf, std::uint32_t from, int n) {
        for (int i = 0; i < n; ++i) {
            r.table.push_back({from + std::uint32_t(i), EditShelf(shelf), i * 10, true, 1});
            r.game.shelves[std::size_t(shelf)].push_back({from + std::uint32_t(i), 1 + i % 3});
        }
    };
    fill(0, 100, 40), fill(1, 200, 12), fill(2, 300, 5), fill(3, 400, 6);
    return r;
}

void TestErrand() {
    {
        auto r = Full(); // from the root, in the shelf that was left there
        CHECK(r.Go(103) == Result::Taken && r.game.hand.key == 103 && r.game.Count(Key::X) == 1 && r.game.Count(Key::A) == 1);
        CHECK(r.game.Count(Key::Right) == 3);
        CHECK(r.Go(101) == Result::Taken && r.game.hand.key == 101 && r.game.Count(Key::B) == 1); // another one is in hand
        r.game.mode = EditMode::Drawer;
        CHECK(r.Go(404) == Result::Taken && r.game.hand.key == 404 && r.game.Count(Key::R) == 3); // another category
        r.game.mode = EditMode::Brush, r.game.shelf = 6; // a floor, past a shut one
        CHECK(r.Go(302) == Result::Taken && r.game.hand.key == 302 && r.game.Count(Key::L) == 3);
        r.game.mode = EditMode::Drawer, r.game.shelf = 0, r.game.at = 39; // far away
        CHECK(r.Go(100) == Result::Taken && r.game.hand.key == 100);
    }
    {
        auto r = Full(); // the drawer is not in the order of the table
        std::ranges::reverse(r.game.shelves[1]);
        r.game.at = 3;
        CHECK(r.Go(203) == Result::Taken && r.game.hand.key == 203);
        auto s = Full();
        std::swap(s.game.shelves[0][4], s.game.shelves[0][9]);
        CHECK(s.Go(104) == Result::Taken && s.game.hand.key == 104);
    }
    {
        auto r = Full(); // it does not show all that the table has, and one name cannot be read
        auto& tiles = r.game.shelves[0];
        tiles.erase(tiles.begin() + 2, tiles.begin() + 9);
        r.strange = {110};
        CHECK(r.Go(112) == Result::Taken && r.game.hand.key == 112);
        CHECK(r.Go(105) == Result::Lost && r.game.hand.key == 112 && r.game.Count(Key::A) == 1); // not there at all
    }
    {
        auto r = Full(); // one place for each colour: the first ones have run out
        auto& tiles = r.game.shelves[0];
        tiles[5].count = 0;
        tiles.insert(tiles.begin() + 6, {{105, 0}, {105, 2}, {105, 0}});
        r.table[5].colours = 4;
        CHECK(r.Go(105) == Result::Taken && r.game.hand.count == 2);
        r.game.mode = EditMode::Drawer, r.game.at = 20; // from the other side
        CHECK(r.Go(105) == Result::Taken && r.game.hand.count == 2);
        r.game.mode = EditMode::Drawer, r.game.at = 8; // from the last of them
        CHECK(r.Go(105) == Result::Taken && r.game.hand.count == 2);
        tiles[7].count = 0;
        r.game.mode = EditMode::Drawer, r.game.at = 0;
        CHECK(r.Go(105) == Result::NoneLeft && r.game.Count(Key::A) == 3);
    }
    {
        auto r = Full(); // none left: never "A"
        r.game.shelves[0][2].count = 0;
        CHECK(r.Go(102) == Result::NoneLeft && r.game.Count(Key::A) == 0 && r.game.mode == EditMode::Drawer);
        r.game.shelves[1].clear(); // an empty shelf: the hand is on the way to the shop
        CHECK(r.Go(204) == Result::NoneLeft && r.game.Count(Key::A) == 0);
        r.game.open[3] = false; // a shelf that cannot be chosen
        CHECK(r.Go(401) == Result::Lost);
    }
    {
        auto r = Full(); // a touch, another screen, a host that sleeps: all goes up, nothing more
        CHECK(r.Start(130));
        for (int i = 0; i < 150; ++i)
            r.Step(i);
        CHECK(r.pad.Busy());
        const auto keys = r.game.keys.size();
        r.pad.Touched();
        for (int i = 0; i < 200; ++i)
            r.Step(i), CHECK(!r.pad.Down());
        CHECK(r.game.keys.size() == keys && r.errand->result == Result::Under && r.pad.Last().why == pad::Why::Player);
        CHECK(r.Start(130));
        r.screen = Screen::ShopBuilding;
        for (int i = 0; i < 200; ++i)
            r.Step(i);
        CHECK(!r.pad.Busy() && r.pad.Last().why == pad::Why::Unexpected && r.game.keys.size() <= keys + 1);
        r.screen = Screen::Building;
        CHECK(r.Start(130));
        r.Step(1), r.now += 2'000'000, r.Step(1);
        CHECK(r.pad.Last().why == pad::Why::Hidden);
    }
    {
        auto r = Full(); // a game whose screens never settle
        r.game.slow = 100'000;
        CHECK(r.Go(103) != Result::Taken && r.game.keys.size() == 1 && r.pad.Last().why == pad::Why::TooLong);
    }
    for (int from = 0; from < 40; from += 3) // from anywhere to anywhere, the names late or not
        for (std::uint32_t to = 100; to < 140; to += 7) {
            auto r = Full();
            r.game.at = from, r.late = from % 2;
            CHECK(r.Go(to) == Result::Taken && r.game.hand.key == to && r.game.Count(Key::A) == 1);
        }
}

// ---- The picture of the game: painted by hand, at the places the captures gave -----------------------------------

struct Painted : context_test::Image {
    void Dot(int x, int y, unsigned c, int r = 5) { Fill(2 * r, 2 * r, x, y, c); }
    void Plate(int left, int right, bool on) { Fill(right - left, 84, (left + right) / 2, 993, on ? 0xFFFFFF : 0xB1B3BA); }
    void Ink(const tlc::Mask& m, int x0, int y0) { // on what is there, in linear light, as the game
        for (int y = 0; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x) {
                const float a = float(m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)]) / 255;
                if (a <= 0)
                    continue;
                const auto under = Get(x0 + x, y0 + y);
                const auto mix = [&](int shift) {
                    const auto lin = [](unsigned v) { return tlc::draw::LinearTable()[v]; };
                    const float v = lin(0x002240u >> shift & 255) * a + lin(under >> shift & 255) * (1 - a);
                    return unsigned(tlc::draw::SrgbTable()[std::size_t(v * 4096 + .5f)]) << shift;
                };
                Set(x0 + x, y0 + y, mix(16) | mix(8) | mix(0));
            }
    }
};
// `art`: to write the names, else they are left out.
Bytes PaintedGame(const Game& g, const tlc::GameArt* art, const std::function<std::string(std::uint32_t)>& name) {
    Painted i;
    const auto s = g.Sight();
    const auto write = [&](std::uint32_t key, tlc::EditText where, int cx, int cy, bool left) {
        if (!art)
            return 0;
        const auto m = tlc::EditNames::Draw(*art, name(key), where);
        i.Ink(m, left ? cx : cx - m.width / 2, cy - m.height / 2);
        return m.width;
    };
    if (s.mode == EditMode::Root) {
        i.End(0xFF8000);
        i.CameraKey();
        i.Dot(1276, 60, s.undo ? 0xFCFCFC : 0x7B7B7B, 8), i.Dot(1394, 60, s.redo ? 0xFCFCFC : 0x7B7B7B, 8);
        i.Dot(1574, 60, s.above ? 0xFCFCFC : 0x7B7B7B);
    } else if (s.mode == EditMode::Drawer) {
        i.Fill(1920, 340, 960, 910, 0xFFF2CA);
        i.Plates(488, 1430, 712); // as captured: the L and R of the eight categories
        for (int k = 0; k < 8; ++k)
            i.Dot(553 + 108 * k, 686, k == s.shelf ? 0xFF8001 : s.open[std::size_t(k)] ? 0xFFF2CA : 0xA5A9A3, 8);
        if (s.slot >= 0) {
            const int x = 330 + 252 * s.slot;
            i.Fill(640, 72, std::max(x, 340), 767, 0xFFFFFF), i.Dot(x, 808, 0xFFFFFF, 6);
            write(*g.Named(), tlc::EditText::Balloon, std::max(x, 340), 767, false);
            if (s.owned)
                i.Fill(52, 52, x - 85, 1010, 0xFFFFFF);
            if (s.buy)
                i.Fill(34, 34, x - 66, 940, 0x002240);
        }
    } else if (s.mode == EditMode::Hand || s.mode == EditMode::Dropper) {
        i.CameraKey();
        if (s.moved)
            i.Fill(700, 100, 350, 75, 0x32B622);
        else
            i.Fill(1000, 104, 500, 99, 0xFFF3CD);
        if (!s.moved) {
            const int w = write(g.hand.key, tlc::EditText::Hand, 96, 100, true);
            i.Fill(70, 70, 96 + w + 110, 100, 0xFFFFFF);
            if (art)
                i.Ink(tlc::EditNames::Draw(*art, std::to_string(g.hand.count), tlc::EditText::Number), 96 + w + 98, 84);
            i.Plate(770, 1042, s.turn), i.Plate(1064, 1280, s.dropper);
            for (const auto& [x, y] : {std::pair{760, 950}, {785, 962}, {838, 938}})
                i.Dot(x, y, s.turn ? 0x002240 : 0xB1B3BA);
        } else {
            const int on = s.house ? 294 : 0;
            i.Plate(1006 + on, 1278 + on, s.turn);
            for (const auto& [x, y] : {std::pair{995, 950}, {1022, 962}, {1074, 938}})
                i.Dot(x + on, y, 0x002240);
        }
        if (!s.house)
            i.Plate(1302, 1573, s.put_away);
        i.Plate(1596, 1868, s.place);
    } else if (s.mode == EditMode::Brush) {
        i.CameraKey();
        i.Plate(920, 1345, true), i.Plate(1368, 1628, true), i.Plate(1650, 1866, true);
        i.Dot(964, 992, 0x002240), i.Dot(992, 992, 0x002240);
    }
    return std::move(i.rgba);
}

void TestSight() {
    const auto none = [](std::uint32_t) { return std::string{}; };
    auto g = Full().game;
    const auto same = [&] {
        const auto seen = tlc::SightOf(PaintedGame(g, nullptr, none).data());
        if (seen != g.Sight())
            std::printf("mode %d, seen %d, shelf %d %d, slot %d %d\n", int(g.mode), int(seen.mode), g.shelf, seen.shelf, g.Sight().slot, seen.slot);
        CHECK(seen == g.Sight());
    };
    same(), g.placed = 1, same();
    g.mode = EditMode::Drawer;
    for (const int k : {0, 1, 2, 3, 5, 6})
        g.shelf = k, g.at = k % 6, g.shelves[4] = g.shelves[5] = g.shelves[6] = g.shelves[0], same();
    g.shelf = 0, g.shelves[0][2].count = 0, g.at = 2, same();
    g.shop_focus = true, same();
    g.mode = EditMode::Hand, same();
    g.can_place = false, same(), g.placed = 0, same();
    g.moved = true, same(), g.can_place = true, same();
    g.house = true, same(), g.can_place = false, same(), g.can_place = true, g.house = false;
    g.moved = false, g.mode = EditMode::Dropper, same();
    g.mode = EditMode::Brush, same();
    CHECK(tlc::SightOf(context_test::Hud().data()).mode == EditMode::None && tlc::SightOf(nullptr).mode == EditMode::None);
    for (const auto& paper : context_test::Papers)
        CHECK(tlc::SightOf(context_test::Shop(paper).data()).mode == EditMode::None);
    // Plates alone, without what says which ones they are: none of ours.
    Painted bare;
    bare.CameraKey();
    for (const auto& [a, b] : {std::pair{770, 1042}, {1064, 1280}, {1302, 1573}, {1596, 1868}})
        bare.Plate(a, b, true);
    CHECK(tlc::SightOf(bare.rgba.data()).mode == EditMode::None);
}

// ---- The whole page, with the game's files ------------------------------------------------------------------------

struct Kit final : tlc::PageDraw {
    std::shared_ptr<const tlc::GameArt> art;
    std::shared_ptr<const tlc::Catalog> catalog;
    std::shared_ptr<const tlc::Messages> words;
    tlc::RomReader read;
    mutable std::map<std::string, std::shared_ptr<const tlc::Picture>> icons;
    const tlc::GameArt& Art() const override { return *art; }
    tlc::RomReader Rom() const override { return read; }
    tlc::IconSource Icons() const override {
        return [this](const std::string& path, int side) {
            auto& at = icons[path + "@" + std::to_string(side)];
            if (!at)
                if (auto p = tlc::IconPicture(read, path, Astc(), side))
                    at = std::make_shared<const tlc::Picture>(std::move(*p));
            return at;
        };
    }
    std::shared_ptr<const tlc::Catalog> Tables() const override { return catalog; }
    std::shared_ptr<const tlc::Messages> Words() const override { return words; }
    tlc::Lang Language() const override { return tlc::Lang::EUfr; }
    tlc::AstcDecoder Astc() const override { return {&EdenAstc, nullptr}; }
};

// The host, its worker and the module in one.
struct Stage {
    Kit& kit;
    BuildPage page;
    page_test::Tick tick;
    pad::Driver pad;
    Game game;
    std::map<std::string, tlc::Picture> pictures; // by whole key, without its end
    std::function<std::string(std::uint32_t)> name;
    std::function<Bytes()> frame; // else the painted game
    pad::Picture seen;
    int worst_ms = 0;
    unsigned ticks = 0;

    explicit Stage(Kit& k) : kit{k} {
        tick.driver = &pad;
        name = [this](std::uint32_t key) {
            const auto* item = kit.catalog->Find(tlc::Shelf::MapObject, key);
            return item && item->name ? tlc::ShownName(*item->name).value_or("") : "";
        };
    }
    const tlc::Picture* Ask(const std::string& text) {
        constexpr std::string_view Prefix = "module:tlc:build:";
        const auto key = text.substr(0, text.find('#'));
        CHECK(key.starts_with(Prefix));
        if (const auto at = pictures.find(key); at != pictures.end())
            return &at->second;
        const auto start = std::chrono::steady_clock::now();
        auto p = page.Draw(kit, key.substr(Prefix.size()));
        worst_ms = std::max(worst_ms, int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
        if (!p)
            std::printf("no picture: %s\n", key.c_str());
        CHECK(p && p->width && p->rgba.size() == std::size_t(p->width) * p->height * 4);
        return p ? &(pictures[key] = std::move(*p)) : nullptr;
    }
    void Look() {
        const auto rgba = frame ? frame() : PaintedGame(game, &*kit.art, name);
        seen = {tlc::ScreenOf({rgba.data(), 1}).screen, seen.sample + 1, tick.now};
        tick.context.seen.screen = seen.screen;
        page.Look(rgba.data(), seen.sample, seen.asked_at);
    }
    void Step() {
        tick.Next(Tick);
        if (ticks++ % 32 == 0)
            Look();
        pad.Step(tick.now, seen);
        game.Step(pad.Down());
        page.Publish(tick);
        // All that has a src_bind in the manifest and is there.
        if (tick.ints["build.works"])
            for (const auto& [key, text] : tick.texts)
                if (text.starts_with("module:tlc:build:"))
                    Ask(text);
        if (tick.ints["build.asks"])
            Ask(tick.texts["build.base.src"]);
    }
    void Rest(int n = 70) {
        for (int i = 0; i < n; ++i)
            Step();
    }
    bool Act(const char* action, std::int64_t argument = 0) { return page.Act(tick, action, argument); }
    bool Tool(BuildTool t) { return Act("build_tool", std::int64_t(t)); }
    void Touch(double x, double y) { // from the middle of the pad
        tick.values["@view_touch_down:build.grip"] = 1;
        tick.values["@view_touch_x:build.grip"] = BuildPage::PadX + BuildPage::PadSide / 2. + x;
        tick.values["@view_touch_y:build.grip"] = BuildPage::PadY + BuildPage::PadSide / 2. + y;
    }
    void Release() { tick.values["@view_touch_down:build.grip"] = 0; }
};

bool Open(Kit& kit, const char* romfs) {
    kit.read = [dir = std::filesystem::path{romfs}](const std::string& path) -> std::optional<tlc::ByteVector> {
        auto file = Slurp(dir / path);
        return file.empty() ? std::nullopt : std::optional{std::move(file)};
    };
    kit.art = tlc::GameArt::Load(kit.read, nullptr, tlc::Lang::EUfr);
    if (auto catalog = tlc::Catalog::Load(kit.read, "EUfr"))
        kit.catalog = std::make_shared<const tlc::Catalog>(std::move(*catalog));
    if (kit.art)
        kit.words = std::make_shared<const tlc::Messages>(tlc::GameArt::LoadWords(kit.read, "EUfr"));
    return kit.art && kit.catalog;
}
bool Give(BuildPage& page, const std::filesystem::path& dir, std::uint32_t generation) {
    const auto player = tlc::SaveContainer::Parse(Slurp(dir / "Player.sav")), mii = tlc::SaveContainer::Parse(Slurp(dir / "Mii.sav")),
               map = tlc::SaveContainer::Parse(Slurp(dir / "Map.sav"));
    if (!player || !mii || !map)
        return false;
    const auto island = tlc::DecodeIsland(&*player, &*mii, &*map);
    const std::function<std::optional<tlc::ByteVector>(const std::string&)> file = [](const std::string&) { return std::nullopt; };
    page.Save({generation, island, *player, *mii, *map, file, false});
    return true;
}

void TestPage(const char* save_dir, const char* romfs) {
    Kit kit;
    CHECK(Open(kit, romfs));
    if (!kit.art || !kit.catalog)
        return;
    const auto data = tlc::BuildData::Load(kit.read, *kit.catalog);
    CHECK(data.has_value());
    if (!data)
        return;
    // The order of the drawer, against the two captures that show two things.
    const auto sort = [&](const char* actor) { return data->places.at(tlc::Murmur3(actor)); };
    std::map<EditShelf, std::multiset<int>> order;
    for (const auto& item : kit.catalog->Items())
        if (const auto at = data->places.find(item.hash); item.shelf == tlc::Shelf::MapObject && !item.parent && at != data->places.end())
            order[at->second.shelf].insert(at->second.sort);
    CHECK(order.size() == 4 && sort("ObjBenchPark").shelf == EditShelf::Object);
    for (const auto& [shelf, sorts] : order) {
        int ties = 0;
        for (auto i = sorts.begin(); i != sorts.end(); ++i)
            ties += i != sorts.begin() && *std::prev(i) == *i;
        std::printf("build: shelf %d, %zu things, %d in a tie\n", int(shelf), sorts.size(), ties);
        CHECK(ties <= 2);
    }

    Stage s{kit};
    CHECK(Give(s.page, save_dir, 1));
    s.Rest(40);
    const auto* known = s.page.Known();
    CHECK(known && s.tick.ints["build.works"] == 1);
    if (!known)
        return;
    for (const char* bad : {"", "card", "card:o", "card:00000000:1:9", "card:0000000:1:1", "shelf:9:0", "plate:99:0", "plate:8", "pill:99", "pill", "pad:zz", "map"})
        CHECK(!s.page.Draw(kit, bad));
    // The game of this save: every thing had, in the order of the table, a drawer for each.
    std::vector<const BuildPage::Thing*> stock;
    for (const auto& t : known->things) {
        if (t.drawer.listed)
            s.game.shelves[std::size_t(t.drawer.shelf)].push_back({t.drawer.key, t.count});
        if (t.count > 0)
            stock.push_back(&t);
    }
    std::printf("build: %zu things, %zu in stock\n", known->things.size(), stock.size());
    CHECK(!stock.empty());
    if (stock.empty())
        return;
    s.Rest();
    CHECK(s.tick.ints["build.k0.on"] == 1 && s.tick.ints["build.pad"] == 0 && s.tick.ints["build.where"] == 0 && s.tick.ints["build.above"] == 1);
    for (int i = 0; i < int(BuildPage::Cards); ++i) // the host adds it to the place the manifest gives
        CHECK(!s.tick.ints["build.k" + std::to_string(i) + ".on"] || s.tick.ints["build.k" + std::to_string(i) + ".x"] == 0);
    CHECK(s.game.keys.empty()); // nothing by itself
    // A touch below, the thing in hand above, the pad.
    const auto wanted = *stock.back();
    const auto card = (stock.size() - 1) % BuildPage::Cards;
    for (std::size_t i = 0; i < (stock.size() - 1) / BuildPage::Cards; ++i)
        CHECK(s.Act("build_page", 1));
    CHECK(s.Act("build_card", std::int64_t(card)));
    for (int i = 0; i < 60 * 15 && s.pad.Busy(); ++i)
        s.Step();
    s.Rest();
    CHECK(s.game.mode == EditMode::Hand && s.game.hand.key == wanted.drawer.key && s.game.bought == 0 && s.game.shops == 0);
    CHECK(s.page.Shown() == BuildPage::View::Pad && s.tick.ints["build.pad"] == 1 && s.page.Left(wanted) == s.game.hand.count);
    CHECK(s.tick.ints["build.p6.on"] == 1 && s.tick.texts["build.p7.src"].starts_with("module:tlc:build:plate:0:0"));
    // The finger: the stick far from the middle, the cross near it, nothing in it, nothing once it is up.
    const auto push = [&](double x, double y, std::set<Key> keys) {
        s.game.keys.clear();
        s.Touch(x, y);
        s.Rest(60);
        CHECK(s.tick.ints["build.knob"] == 1);
        CHECK((std::set<Key>(s.game.keys.begin(), s.game.keys.end()) == keys));
        s.Release();
        s.Rest(3);
        CHECK(!s.pad.Down() && !s.pad.Busy());
    };
    push(300, 10, {Key::StickRight}), push(-10, -300, {Key::StickUp}), push(-120, 0, {Key::Left}), push(0, 100, {Key::Down});
    push(10, 10, {}), push(250, 250, {Key::StickDownRight}), push(-250, 240, {Key::StickDownLeft}), push(250, -250, {Key::StickUpRight}),
        push(-240, -250, {Key::StickUpLeft}), push(-100, -90, {Key::Left, Key::Up});
    // Its keys, when the game has them.
    s.game.keys.clear();
    CHECK(s.Tool(BuildTool::TurnLeft) && s.Tool(BuildTool::TurnRight) && s.Tool(BuildTool::TurnRight) && !s.Tool(BuildTool::PutAway));
    s.Rest();
    CHECK((s.game.keys == std::vector{Key::L, Key::R, Key::R}));
    CHECK(s.Act("build_place") && !s.Act("build_place"));
    s.Rest(130);
    CHECK(s.game.placed == 1 && s.tick.texts["build.p7.src"].starts_with("module:tlc:build:plate:0:1"));
    CHECK(s.Tool(BuildTool::PutAway)); // "undo" of a new thing
    s.Rest(130);
    CHECK(s.game.keys.back() == Key::X && s.game.shops == 0);
    s.game.can_place = false;
    s.Rest();
    CHECK(!s.Act("build_place") && s.tick.ints["build.p8.on"] == 1);
    s.game.can_place = true;
    s.Look(), s.Step();
    CHECK(s.Act("build_place")); // the game has changed under the finger: the look before the key says no
    s.game.mode = EditMode::Drawer;
    const auto placed = s.game.placed;
    s.Rest(130);
    CHECK(s.game.placed == placed && s.game.bought == 0 && s.page.Shown() == BuildPage::View::Tray);
    // Put down from below: the game writes no number any more, and has one less.
    s.game.mode = EditMode::Hand, s.game.moved = false, s.game.drops = true;
    s.Rest();
    const int had = s.page.Left(wanted);
    CHECK(had == s.game.hand.count && s.Act("build_place"));
    s.Rest(130);
    std::printf("build: %d left, then %d, mode %d, placed %d of %d\n", had, s.page.Left(wanted), int(s.game.mode), s.game.placed, placed);
    CHECK(s.game.mode == EditMode::Root && s.game.placed == placed + 1 && s.page.Left(wanted) == had - 1);
    s.Rest(130);
    CHECK(s.page.Left(wanted) == had - 1);
    // [LIVE] The game's own numbers, long before a save: the same one first, not one less again; then more are bought; then
    // none is left, and its place is kept.
    {
        auto file = Slurp(std::filesystem::path{save_dir} / "Player.sav");
        const auto owned = [&](int count) { // of one colour, and nothing of the others
            auto now = file;
            const auto u32 = [&](std::size_t at) { std::uint32_t v; std::memcpy(&v, now.data() + at, 4); return v; };
            std::size_t keys = 0, own = 0;
            for (std::size_t at = 0x20; at < u32(8); at += 8)
                if (u32(at) == tlc::Murmur3("Player.BuildingInfo2.KeyHash"))
                    keys = u32(at + 4);
                else if (u32(at) == tlc::Murmur3("Player.BuildingInfo2.OwnNum"))
                    own = u32(at + 4);
            for (std::size_t i = 1; i <= u32(keys); ++i) {
                const auto* item = kit.catalog->Find(tlc::Shelf::MapObject, u32(keys + i * 4));
                if (!item || item->parent.value_or(item->hash) != wanted.drawer.key)
                    continue;
                const std::uint32_t v = item->hash == wanted.drawer.key ? std::uint32_t(count) : 0;
                std::memcpy(now.data() + own + i * 4, &v, 4);
            }
            const auto player = tlc::SaveContainer::Parse(now);
            s.page.Owned(&*player, true);
            s.Rest(240);
            return s.page.Left(*s.page.Known()->Find(wanted.drawer.key));
        };
        const int first = owned(had - 1), more = owned(had + 4), none = owned(0), again = owned(had - 1);
        std::printf("build: the game's own %d, %d, %d, %d of %d\n", first, more, none, again, had);
        CHECK(first == had - 1 && more == had + 4 && none == 0 && again == had - 1);
        s.page.Owned(nullptr, false);
        s.Rest(30);
        CHECK(s.page.Left(*s.page.Known()->Find(wanted.drawer.key)) == had - 1);
    }
    s.game.drops = false, s.game.mode = EditMode::Drawer;
    s.Rest();
    // A thing of the island, taken above.
    s.game.mode = EditMode::Hand, s.game.moved = true;
    s.Rest();
    CHECK(s.page.Shown() == BuildPage::View::Pad && s.tick.ints["build.p6.on"] == 0 && s.tick.texts["build.p7.src"].starts_with("module:tlc:build:plate:7:1"));
    CHECK(s.Tool(BuildTool::PutAway));
    s.Rest(130);
    CHECK(s.game.keys.back() == Key::Y && s.game.mode == EditMode::Root && s.page.Shown() == BuildPage::View::Tray);
    CHECK(s.tick.ints["build.past"] == 1 && s.Tool(BuildTool::Undo) && !s.Tool(BuildTool::Redo) && !s.Tool(BuildTool::Place));
    s.Rest();
    CHECK(s.game.keys.back() == Key::L);
    // Any touch stops the hand; the same card once more does not start it again.
    CHECK(s.Act("build_card", std::int64_t(card)));
    s.Rest(5);
    CHECK(s.pad.Busy() && s.Act("build_card", std::int64_t(card)) && !s.pad.Busy());
    s.Rest();
    CHECK(s.game.mode != EditMode::Hand && !s.pad.Busy());
    // Out of the editor: what there is, pale; nothing can be pressed.
    s.frame = [] { return context_test::Hud(); };
    s.Rest(200);
    CHECK(s.tick.ints["build.where"] == 1 && s.tick.ints["build.tray_fx"] == 110 && s.tick.ints["build.k0.on"] == 1);
    s.game.keys.clear();
    CHECK(!s.Act("build_card", 0) && !s.Act("build_place") && !s.Tool(BuildTool::Back) && s.Act("build_shelf", 2) && s.game.keys.empty());
    s.tick.driver = nullptr;
    s.Rest(40);
    CHECK(!s.Act("build_card", 0));
    std::printf("build: %zu pictures, %d ms at most\n", s.pictures.size(), s.worst_ms);
}

} // namespace build_test

void TestBuildPage(const char* save_dir, const char* romfs, const char*) {
    build_test::TestErrand();
    build_test::TestSight();
    if (save_dir && romfs)
        build_test::TestPage(save_dir, romfs);
}
