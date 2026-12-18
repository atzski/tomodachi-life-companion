// SPDX-License-Identifier: GPL-3.0-or-later
// The screens of the game (src/screen_context.*) on made-up pictures, drawn from the same layouts as the
// table, and on real ones when TLC_CAPTURES names a folder of them (outside the repository): raw RGBA 1920
// x 1080, "<state>_<anything>.raw", "none_..." when only a context would be wrong; sRGB: a screenshot by adb
// is in Display P3 and must be converted (docs/REVERSE_ENGINEERING.md). The pages that follow
// (src/context_nav.h) against a model of the host's page binds; then both through the module.

namespace context_test {

using tlc::Screen;
using tlc::Splash;
namespace nav = tlc::nav;

tlc::Seen SeeBoth(const Bytes& rgba) {
    const auto full = tlc::ScreenOf({rgba.data(), 1});
    Bytes half(960 * 540 * 4); // the witness's frames say the same
    for (int y = 0; y < 540; ++y)
        for (int x = 0; x < 960; ++x)
            std::memcpy(half.data() + (std::size_t(y) * 960 + std::size_t(x)) * 4, rgba.data() + (std::size_t(y) * 2 * 1920 + std::size_t(x) * 2) * 4, 4);
    CHECK(tlc::ScreenOf({half.data(), 2}) == full);
    return full;
}

struct Image {
    Bytes rgba = Bytes(tlc::FrameBytes);
    Image() { Scene(); }
    void Set(int x, int y, unsigned c) {
        if (x < 0 || y < 0 || x >= 1920 || y >= 1080)
            return;
        auto* p = rgba.data() + (std::size_t(y) * 1920 + std::size_t(x)) * 4;
        p[0] = std::uint8_t(c >> 16), p[1] = std::uint8_t(c >> 8), p[2] = std::uint8_t(c), p[3] = 255;
    }
    unsigned Get(int x, int y) const {
        const auto* p = rgba.data() + (std::size_t(y) * 1920 + std::size_t(x)) * 4;
        return unsigned(p[0]) << 16 | unsigned(p[1]) << 8 | p[2];
    }
    // A thing of the layouts: its size at its centre.
    template <class F>
    void Centre(int w, int h, int cx, int cy, F colour) {
        for (int y = cy - h / 2; y < cy + (h + 1) / 2; ++y)
            for (int x = cx - w / 2; x < cx + (w + 1) / 2; ++x)
                if (x >= 0 && y >= 0 && x < 1920 && y < 1080)
                    Set(x, y, colour(x, y));
    }
    void Fill(int w, int h, int cx, int cy, unsigned c) {
        Centre(w, h, cx, cy, [=](int, int) { return c; });
    }
    void Scene() { // greens and blues that slide: the island from above
        for (int y = 0; y < 1080; ++y)
            for (int x = 0; x < 1920; ++x)
                Set(x, y, unsigned(70 + (x / 8 + y / 5) % 60) << 16 | unsigned(130 + (x / 11 + y / 9) % 70) << 8 | unsigned(90 + (x / 7) % 80));
    }
    void Print(unsigned a, unsigned b) { // a paper printed in two tones
        Centre(1920, 1080, 960, 540, [=](int x, int y) { return (x / 23 + y / 17) % 3 ? a : b; });
    }
    void Shade(int w, int h, int cx, int cy, double keep) { // black over what is there, in linear light
        Centre(w, h, cx, cy, [&](int x, int y) {
            const auto c = Get(x, y);
            const auto f = [&](unsigned v) { return unsigned(std::lround(255 * std::pow(std::pow(v / 255.0, 2.2) * keep, 1 / 2.2))); };
            return f(c >> 16 & 255) << 16 | f(c >> 8 & 255) << 8 | f(c & 255);
        });
    }
    void Wallet(bool high) {
        const int y = high ? 66 : 1014;
        Shade(370, 68, 1704, y, 1 - 200 / 255.0);
        Fill(24, 36, 1556, y, 0xFFFFFF);
        Fill(120, 24, 1760, y, 0xFFFFFF); // its number
    }
    void End(unsigned c) { Fill(412, 115, 235, 62, c); }
    void Band(unsigned a, unsigned b) { // the shop's categories, in the tones of its splash
        Centre(1920, 110, 960, 55, [=](int x, int y) { return (x / 23 + y / 17) % 3 ? a : b; });
    }
    void CameraKey(unsigned icon = 0xFFFFFF) { // building's: white on a dark band
        Shade(454, 81, 1672, 64, 1 - 150 / 255.0);
        Fill(24, 22, 1852, 46, icon);
        Fill(26, 22, 1818, 80, icon);
    }
    void Disc(int w, int h, int cx, int cy, int key_x, int box) { // facing a resident: cream, its key, its drawing
        Centre(w, h, cx, cy, [&](int x, int y) {
            const double a = 2.0 * (x - cx) / w, b = 2.0 * (y - cy) / h;
            return a * a + b * b < 1 ? (x / 23 + y / 17) % 3 ? 0xFFF3CDu : 0xFFEEBBu : Get(x, y);
        });
        Fill(80, 100, box, 950, 0xFFFFFF), Fill(32, 34, key_x, 1010, 0x002240);
    }
    void Discs() {
        Disc(160, 156, 1598, 971, 1554, 1600), Fill(20, 40, 1598, 962, 0x002240);
        Disc(174, 170, 1799, 964, 1756, 1800), Fill(20, 20, 1770, 942, 0x002240);
    }
    void Plates(int left, int right, int y) { // the L and the R of a drawer
        Fill(42, 36, left, y, 0x002240), Fill(40, 36, right, y + 1, 0x002240);
        Fill(16, 6, left - 1, y + 11, 0xFFF3CD), Fill(8, 18, right - 6, y + 3, 0xFFF3CD);
    }
    void Drawer(int left, int right) { // cream, and the L and R on each side of its categories
        Centre(1920, 320, 960, 920, [](int x, int y) { return (x / 23 + y / 17) % 3 ? 0xFFF3CDu : 0xFFEEBBu; });
        Plates(left, right, 712);
    }
    tlc::Seen See() const { return SeeBoth(rgba); }
};

struct ShopPaper {
    Screen screen;
    unsigned dark, light, band, print;
};
constexpr ShopPaper Papers[]{{Screen::ShopFood, 0xFFE5B9, 0xFDDEAA, 0xFFA800, 0xFFB122},
                             {Screen::ShopClothes, 0xECF3F5, 0xE7F0F3, 0xABC4F7, 0xB9CDFA},
                             {Screen::ShopInterior, 0xF1E8E1, 0xEEE2D8, 0xE2DAD1, 0xEAE0D6},
                             {Screen::ShopGoods, 0xFDEDDD, 0xF9E8D6, 0xFF9494, 0xFF9F9F},
                             {Screen::ShopBuilding, 0xEEE5CE, 0xEBDFC5, 0xA7CA00, 0xACD026},
                             {Screen::ShopTreasure, 0xEDEAD8, 0xE7E2CD, 0x698245, 0x768E55}};
Bytes Building() {
    Image i;
    i.End(0xFF8000);
    return std::move(i.rgba);
}
Bytes Shop(const ShopPaper& p) {
    Image i;
    i.Print(p.dark, p.light), i.Band(p.band, p.print);
    i.Wallet(p.screen == Screen::ShopTreasure);
    return std::move(i.rgba);
}
Bytes Hud() { // what the captures show of it
    Image i;
    i.Fill(60, 90, 1680, 980, 0xFFFFFF);
    for (const int y : {960, 983, 1006})
        i.Fill(64, 12, 1815, y, 0xFFFFFF);
    return std::move(i.rgba);
}

Bytes Room() { // inside a house: "B, leave the house", the house with its door and the arrow
    Image i;
    i.rgba = Hud();
    i.Fill(36, 12, 136, 1000, 0xFFFFFF), i.Fill(8, 10, 136, 992, 0xFFFFFF), i.Fill(30, 20, 136, 1014, 0xFFFFFF);
    i.Fill(10, 14, 136, 1014, 0x202020), i.Fill(8, 20, 136, 1032, 0xFFFFFF);
    return std::move(i.rgba);
}

void TestScreens() {
    Image i;
    CHECK(i.See() == tlc::Seen{});
    for (const unsigned c : {0x000000u, 0xFFFFFFu, 0x808080u}) { // the game's fades
        i.Fill(1920, 1080, 960, 540, c);
        CHECK(i.See().screen == Screen::Unknown);
    }
    i.Fill(1920, 1080, 960, 540, 0xFFC100);
    CHECK(i.See().screen == Screen::Wipe);

    // Each shop by its band, its paper and its wallet, where that shop has it. None of the three is enough.
    for (const auto& p : Papers) {
        Image s;
        const bool high = p.screen == Screen::ShopTreasure;
        s.Print(p.dark, p.light), s.Wallet(high);
        CHECK(!tlc::IsShop(s.See().screen) && s.See().screen != Screen::ShopPaper);
        const auto& other = Papers[&p == Papers ? 1 : 0];
        s.Print(p.dark, p.light), s.Band(other.band, other.print), s.Wallet(high);
        CHECK(!tlc::IsShop(s.See().screen));
        s.Print(p.dark, p.light), s.Band(p.band, p.print);
        CHECK(s.See().screen == Screen::ShopPaper);
        s.Wallet(!high);
        CHECK(s.See().screen == Screen::ShopPaper);
        s.Wallet(high);
        CHECK(s.See().screen == p.screen && tlc::IsShop(p.screen));
        // The shopkeeper, on the left in the buy-back shop, his bubble and the goods hide nothing that is read.
        s.Fill(820, 180, high ? 440 : 1480, 114, 0xFFFFFF), s.Fill(500, 600, high ? 300 : 1620, 500, 0x402010);
        s.Fill(1000, 700, high ? 1200 : 660, 560, 0xD03020);
        CHECK(s.See().screen == p.screen);
    }
    // The splashes before them.
    constexpr unsigned Tones[][2]{{0xFFA800, 0xFFB122}, {0xABC4F7, 0xB9CDFA}, {0xA7CA00, 0xACD026}, {0xE2DAD1, 0xEAE0D6},
                                  {0x698245, 0x768E55}, {0xFF9494, 0xFF9F9F}, {0x00E8D6, 0x00F4DD}, {0xFF794B, 0xFF835C}};
    for (int k = 0; k < 8; ++k) {
        Image s;
        s.Print(Tones[k][0], Tones[k][1]);
        CHECK((s.See() == tlc::Seen{Screen::Splash, Splash(k)}));
    }
    // The workshop: the Mii editor has the same paper.
    i.Print(0xFFF3CD, 0xFFEEBB);
    CHECK(i.See().screen == Screen::Workshop);
    { // "show all" of building: the same L and R, high on that paper; other drawers have other widths
        Image page = i;
        page.Plates(485, 1431, 84);
        CHECK(page.See().screen == Screen::Building);
        for (const int half : {256, 583, 419, 148}) {
            Image other = i;
            other.Plates(960 - half, 960 + half, 84);
            CHECK(other.See().screen == Screen::Workshop);
        }
        Image book = i; // the encyclopedia: a scroll in each corner
        for (const int x : {90, 1830})
            for (const int y : {100, 980})
                book.Fill(180, 200, x, y, 0xF5E2A5);
        CHECK(book.See().screen == Screen::Encyclopedia);
    }

    // Building: its button, at rest or pressed; the key of its camera, with or without a name bar; its drawer.
    for (const unsigned c : {0xFF8000u, 0xFF5700u, 0xFF2E00u}) {
        Image b;
        b.End(c);
        CHECK(b.See().screen == Screen::Building);
    }
    struct Bar {
        unsigned colour;
        int y;
    };
    for (const auto& c : {Bar{0x32B822, 75}, Bar{0xFFF3CD, 100}, Bar{0xF9D00D, 100}, Bar{0xFA5A95, 75}, Bar{0x009BEA, 75}}) {
        Image b;
        b.Fill(556, 103, 278, c.y, c.colour); // 103 of its 128 px are drawn (captures)
        CHECK(b.See().screen == Screen::NameBar);
        b.CameraKey();
        CHECK(b.See().screen == Screen::Building);
    }
    {
        Image b;
        b.CameraKey();
        CHECK(b.See().screen == Screen::Building);
        Image grey; // a faded icon, or white all over: no key
        grey.CameraKey(0xA0A0A0);
        CHECK(grey.See().screen == Screen::Unknown);
        Image white;
        white.Fill(400, 120, 1720, 60, 0xFFFFFF);
        CHECK(white.See().screen == Screen::Unknown);
        white.CameraKey(); // the brightest scene behind the band
        CHECK(white.See().screen == Screen::Building);
        Image d;
        d.Drawer(485, 1431);
        CHECK(d.See().screen == Screen::Building);
        d.Fill(454, 120, 1638, 594, 0xFFFFFF); // its "buy" button and a name over a thing
        d.Fill(420, 80, 330, 780, 0xFFFFFF);
        CHECK(d.See().screen == Screen::Building);
        for (const int half : {256, 583, 419, 148}) { // foods, clothes, goods, the house: other widths
            Image e;
            e.Drawer(960 - half, 960 + half);
            CHECK(e.See().screen == Screen::Drawer); // and not a resident faced: cream all around
        }
        for (const unsigned room : {0u, 0xFFF3CDu, 0xE07020u, 0xFFFFFFu, 0x101010u, 0xFF8000u}) { // 0: outside
            Image m;
            if (room)
                m.Centre(1920, 900, 960, 590, [=](int, int) { return room; }); // its ceiling apart
            m.Discs();
            CHECK(m.See().screen == Screen::MiiTouch);
            m.End(0xFF8000); // a card whose heading is of that colour, and speech
            m.Fill(900, 260, 1200, 400, 0xFFFFFF);
            CHECK(m.See().screen == Screen::MiiTouch);
            Image half = m; // coming or going
            for (auto& b : half.rgba)
                b = std::uint8_t((b + 90) / 2);
            CHECK(half.See().screen != Screen::MiiTouch);
            m.Fill(200, 200, 1799, 964, room); // one disc is no proof
            CHECK(m.See().screen != Screen::MiiTouch);
        }
    }
    Image o; // orange all over is no button
    o.Fill(1920, 1080, 960, 540, 0xFF8000);
    CHECK(o.See().screen != Screen::Building);
    CHECK(tlc::ScreenOf({Hud().data(), 1}).screen == Screen::Island);
    { // [LIVE] in a room: the same HUD, and the way out of the house
        CHECK(!tlc::InHouse({Hud().data(), 1}) && !tlc::InHouse({std::vector<std::uint8_t>(tlc::FrameBytes, 255).data(), 1}));
        const auto room = Room();
        CHECK(tlc::InHouse({room.data(), 1}) && tlc::ScreenOf({room.data(), 1}).screen == Screen::Island);
        auto back = Hud(); // with nothing in hand: the arrow that goes back
        const auto dot = [&](int x, int y, std::uint8_t v) { std::fill_n(back.begin() + (y * 1920 + x) * 4, 3, v); };
        for (const auto& [x, y] : {std::pair{62, 1010}, {62, 1016}, {72, 998}, {84, 998}, {80, 994}, {96, 1012}, {72, 1030}, {84, 1030},
                                   {116, 1006}, {130, 1006}, {140, 1008}, {124, 1000}, {126, 998}, {150, 1016}, {152, 1018}, {142, 1030}})
            dot(x, y, 255);
        for (const auto& [x, y] : {std::pair{74, 1012}, {84, 1012}, {136, 1016}, {136, 1020}, {116, 1022}, {114, 994}, {142, 996}, {158, 1002}, {120, 1030}})
            dot(x, y, 40);
        CHECK(tlc::InHouse({back.data(), 1}) && tlc::ScreenOf({back.data(), 1}).screen == Screen::Island);
    }
    for (int s = 0; s < int(Screen::Count); ++s)
        CHECK(std::strchr(tlc::ScreenName(Screen(s)), ' ') == nullptr && tlc::ScreenName(Screen(s))[0] != '?');
}

void TestCaptures() {
    const char* folder = std::getenv("TLC_CAPTURES");
    if (!folder) {
        std::puts("  screens: no real capture given (TLC_CAPTURES)");
        return;
    }
    int seen = 0, wrong = 0;
    for (const auto& file : std::filesystem::directory_iterator{folder}) {
        if (file.path().extension() != ".raw" || file.file_size() != tlc::FrameBytes)
            continue;
        std::ifstream in{file.path(), std::ios::binary};
        Bytes rgba(tlc::FrameBytes);
        in.read(reinterpret_cast<char*>(rgba.data()), std::streamsize(rgba.size()));
        const auto got = SeeBoth(rgba).screen;
        const auto name = file.path().filename().string();
        const auto want = name.substr(0, name.find('_'));
        const auto claim = nav::ClaimOf(got, 1);
        const bool ok = want == "none" ? !claim || !claim->kind : want == tlc::ScreenName(got);
        ++seen, wrong += !ok;
        if (!ok)
            std::printf("  %s: %s\n", name.c_str(), tlc::ScreenName(got));
    }
    std::printf("  screens: %d real captures, %d wrong\n", seen, wrong);
    CHECK(seen > 0 && wrong == 0);
}

// --- the pages ---
// Eden Duo's DrivePageBinds (mod_pages.cpp:37-117), one bind per page: {"point":"nav.tab","equals":k}.
struct Host {
    struct Bind {
        bool armed = false, last = false, pending = false, pending_equal = false;
    };
    std::array<Bind, nav::PageCount> binds{};
    int page = nav::Island;
    bool finger = false;
    int turns = 0;
    void Binds(std::optional<std::int64_t> v) {
        for (int k = 0; k < nav::PageCount; ++k) {
            auto& s = binds[std::size_t(k)];
            if (!v) {
                s.armed = s.pending = false;
                continue;
            }
            const bool eq = *v == k;
            if (!s.armed) {
                s = {true, eq, false, false};
                continue;
            }
            if (eq != s.last)
                s.pending = true, s.pending_equal = s.last = eq;
            if (!s.pending || finger)
                continue;
            s.pending = false;
            if (s.pending_equal)
                turns += page != k, page = k;
        }
    }
};
constexpr auto KBuild = Screen::Building, KShop = Screen::ShopFood, KOver = Screen::Island;
struct World {
    Host host;
    nav::ContextNav nav;
    nav::Us now = 1'000'000;
    std::uint64_t sample = 0;
    std::optional<Screen> sees = Screen::Island;
    bool locked = false;
    World() { host.Binds(0); }
    void See(Screen s) { sees = s; }
    void Tick(bool fresh = true) { // the order of ModRuntime::Tick: module, gestures, binds, drawing
        now += 16'667;
        sample += fresh;
        host.Binds(nav.Step(now, sees ? nav::ClaimOf(*sees, sample) : std::nullopt, host.page, locked));
    }
    void Run(int ms, bool fresh = true) {
        for (int i = 0; i < ms * 60 / 1000; ++i)
            Tick(fresh);
    }
};

void TestFollow() {
    {
        World w; // in, and back
        w.See(KBuild), w.Run(100);
        CHECK(w.host.page == nav::Island);
        w.Run(150);
        CHECK(w.host.page == nav::Build);
        w.Run(600'000); // no end to building but one that is seen
        w.sees.reset(), w.Run(600'000);
        CHECK(w.host.page == nav::Build);
        w.See(KOver), w.Run(500);
        CHECK(w.host.page == nav::Build);
        w.Run(300);
        CHECK(w.host.page == nav::Island);
    }
    {
        World w; // back to the player's last tab; a shop left unseen for 30 s is over
        w.nav.Tab(w.now, nav::Relations), w.Run(3000);
        CHECK(w.host.page == nav::Relations);
        w.See(KShop), w.Run(100);
        CHECK(w.host.page == nav::Shop);
        w.See(Screen::ShopPaper), w.Run(29'000);
        CHECK(w.host.page == nav::Shop);
        w.Run(2000);
        CHECK(w.host.page == nav::Relations);
    }
    {
        World w; // the island's blips between two menus turn nothing; from shop to building without a stop
        w.See(KShop), w.Run(400);
        for (int i = 0; i < 20; ++i)
            w.See(KOver), w.Run(400), w.See(KShop), w.Run(50);
        CHECK(w.host.page == nav::Shop && w.host.turns == 1);
        w.See(KBuild), w.Run(400);
        CHECK(w.host.page == nav::Build && w.host.turns == 2);
    }
    {
        World w; // one picture, however long, is one reading
        w.See(KBuild), w.Run(3000, false);
        CHECK(w.host.page == nav::Island);
        w.Tick(), w.Run(50, false);
        CHECK(w.host.page == nav::Build);
    }
    for (const auto s : {Screen::Workshop, Screen::NameBar, Screen::ShopPaper, Screen::Splash, Screen::Wipe, Screen::Unknown}) {
        World w; // proves nothing: opens nothing
        w.See(s), w.Run(20'000);
        CHECK(w.host.turns == 0);
    }
}
// Which shop opens what: the one of buildings opens the plan; two have nothing that helps, the tab stays.
void TestShops() {
    const std::array<std::pair<Screen, int>, 6> Want{{{Screen::ShopFood, nav::Shop}, {Screen::ShopClothes, nav::Shop},
        {Screen::ShopInterior, nav::Shop}, {Screen::ShopBuilding, nav::Build}, {Screen::ShopGoods, nav::Relations},
        {Screen::ShopTreasure, nav::Relations}}};
    for (const auto& [screen, page] : Want) {
        World w;
        w.nav.Tab(w.now, nav::Relations), w.Run(3000);
        w.See(screen), w.Run(1000);
        CHECK(w.host.page == page && tlc::nav::ScreenOfContext(w.nav.Context()) == screen);
        w.See(KOver), w.Run(1000);
        CHECK(w.host.page == nav::Relations && w.nav.Context() == 0);
    }
    { // from a shop with a page to one without: back to the player's tab, at once
        World w;
        w.nav.Tab(w.now, nav::Items), w.Run(3000);
        w.See(KShop), w.Run(1000);
        CHECK(w.host.page == nav::Shop);
        w.See(Screen::ShopTreasure), w.Run(1000);
        CHECK(w.host.page == nav::Items);
    }
    { // a shop whose page had nothing to say: it opens once it has, unless the player has chosen a tab meanwhile
        for (const bool chose : {false, true}) {
            nav::ContextNav n;
            nav::Us now = 0;
            int page = nav::Items;
            n.Start(page);
            const auto run = [&](int to, int ticks) {
                for (int i = 0; i < ticks; ++i)
                    page = n.Step(now += 16 * nav::Ms, nav::Claim{int(KShop) + 1, to, 1, 0, nav::ShopHold, std::uint64_t(now)}, page, false);
            };
            run(nav::NoPage, 60);
            CHECK(page == nav::Items && n.Context() == int(KShop) + 1);
            if (chose)
                n.Tab(now, page = nav::Relations);
            run(nav::Shop, 200);
            CHECK(page == (chose ? nav::Relations : nav::Shop));
            run(nav::NoPage, 200); // and what is open is not taken back
            CHECK(page == (chose ? nav::Relations : nav::Shop));
        }
    }
    { // its page opened by hand inside it: stays, the player asked for it
        World w;
        w.See(Screen::ShopTreasure), w.Run(1000);
        w.nav.Tab(w.now, nav::Shop), w.Run(5000);
        CHECK(w.host.page == nav::Shop);
    }
}
void TestManual() {
    World w;
    w.See(KShop), w.Run(400);
    w.nav.Tab(w.now, nav::Items), w.Run(10'000);
    CHECK(w.host.page == nav::Items); // the player's tab wins as long as that shop lasts
    w.sees.reset(), w.Run(2000), w.See(KShop), w.Run(3000);
    CHECK(w.host.page == nav::Items); // a hole is not an end
    w.See(KOver), w.Run(1000), w.See(KShop), w.Run(400);
    CHECK(w.host.page == nav::Shop); // the next visit
    w.See(KOver), w.Run(1000);
    CHECK(w.host.page == nav::Items);
    w.nav.Tab(w.now, nav::Residents), w.See(KShop), w.Run(1300);
    CHECK(w.host.page == nav::Residents); // a hand was there a moment ago
    w.Run(400);
    CHECK(w.host.page == nav::Shop);
    // Opened by hand, with nothing in the game: stays, and comes back by hand only.
    World v;
    v.nav.Tab(v.now, nav::Relations), v.Run(2000), v.nav.Tab(v.now, nav::Build), v.Run(20'000);
    CHECK(v.host.page == nav::Build && v.nav.Home() == nav::Relations);
    v.nav.Tab(v.now, v.nav.Home()), v.Run(100);
    CHECK(v.host.page == nav::Relations);
}
void TestLock() {
    World w;
    w.nav.Tab(w.now, nav::Residents), w.locked = true, w.Run(3000), w.See(KBuild), w.Run(5000);
    CHECK(w.host.page == nav::Residents);
    w.nav.Tab(w.now, nav::Relations), w.Run(3000);
    CHECK(w.host.page == nav::Relations); // the tabs still answer
    w.locked = false, w.Run(50);
    CHECK(w.host.page == nav::Relations); // left by hand while it lasted
    w.See(KOver), w.Run(1000), w.See(KBuild), w.Run(400);
    CHECK(w.host.page == nav::Build);
    w.locked = true, w.See(KOver), w.Run(5000);
    CHECK(w.host.page == nav::Build); // kept on the tool
    w.locked = false, w.Run(50);
    CHECK(w.host.page == nav::Relations);
}
void TestFinger() {
    World w;
    w.host.finger = true, w.See(KBuild), w.Run(5000);
    CHECK(w.host.page == nav::Island);
    w.host.finger = false, w.Run(1700);
    CHECK(w.host.page == nav::Build);
    // The finger comes up on the very tick of the request, on a tab: the tab wins.
    for (int lift = 0; lift < 200; ++lift) {
        World v;
        v.host.finger = true, v.See(KBuild);
        for (int i = 0; i < lift; ++i)
            v.Tick();
        v.now += 16'667;
        const int p = v.nav.Step(v.now, nav::ClaimOf(KBuild, ++v.sample), v.host.page, false);
        v.nav.Tab(v.now, nav::Items), v.host.finger = false, v.host.Binds(p);
        v.Tick(), v.Tick();
        CHECK(v.host.page == nav::Items);
        if (lift > 20) {
            v.Run(5000);
            CHECK(v.host.page == nav::Items);
        }
    }
    // The second screen away for a minute: what was half seen must be seen again.
    World h;
    h.See(KBuild), h.Tick(), h.now += 60'000'000, h.Tick();
    CHECK(h.host.page == nav::Island);
    h.Run(400);
    CHECK(h.host.page == nav::Build);
    // The trap of the first page: a first value equal to a bind's "equals" arms it silently.
    Host a, b;
    a.page = b.page = nav::Logo;
    for (int i = 0; i < 100; ++i)
        a.Binds(0);
    CHECK(a.page == nav::Logo);
    b.Binds(nav::Logo), b.Binds(0);
    CHECK(b.page == nav::Island);
}
void TestFuzz() {
    std::uint32_t seed = 7;
    const auto r = [&] { return seed = seed * 1664525u + 1013904223u, seed >> 8; };
    constexpr std::array Kinds{KOver, KBuild, KShop, Screen::ShopGoods, Screen::Workshop, Screen::News};
    for (int run = 0; run < 100; ++run) {
        World w;
        nav::Us last = -1'000'000'000;
        for (int i = 0; i < 4000; ++i) {
            if (r() % 120 == 0) {
                const auto k = r() % (Kinds.size() + 1);
                w.sees = k == Kinds.size() ? std::nullopt : std::optional{Kinds[k]};
            }
            if (r() % 90 == 0)
                w.host.finger = !w.host.finger;
            if (r() % 700 == 0)
                w.locked = !w.locked;
            if (r() % 250 == 0 && !w.host.finger) {
                const int to = int(r() % nav::Logo);
                w.nav.Tab(w.now, to), last = w.now, w.Tick(), w.Tick();
                CHECK(w.host.page == to);
            }
            const int before = w.host.page;
            w.Tick(r() % 3 != 0);
            if (w.host.page != before) { // turned by itself
                CHECK(!w.host.finger && !w.locked && w.now - last >= 1400 * nav::Ms);
                const bool turns = w.nav.Context() && tlc::nav::ScreenOfContext(w.nav.Context()) != Screen::ShopGoods;
                CHECK(turns ? w.host.page >= nav::TabCount : w.host.page < nav::TabCount);
            }
        }
        w.host.finger = w.locked = false;
        w.nav.Tab(w.now, w.nav.Home()), w.See(KOver), w.Run(4000);
        CHECK(w.host.page < nav::TabCount && w.host.page == w.nav.Home());
    }
}

// --- through the module ---
struct ModuleRun {
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    FakeHost host;
    Host binds;
    Bytes frame = Bytes(tlc::FrameBytes); // black
    void* inst = nullptr;
    ModuleRun() {
        host.page = "logo", binds.page = nav::Logo;
        host.UseTextures();
        host.frame = &frame;
        inst = api->create(&host.api, "{}");
        eden_dsmod_get_texture_extensions(EDEN_DSMOD_TEXTURE_EXT_VERSION, EDEN_DSMOD_TEXTURE_EXT_HASH)->configure(inst, &host.textures);
    }
    ~ModuleRun() { api->destroy(inst); }
    void Tick() {
        host.ints.clear(), host.texts.clear();
        api->sample(inst, &host.api);
        static constexpr std::array Names{"ile", "habitants", "relations", "objets", "batir", "boutique", "atelier", "news", "journal", "dessin", "mii", "logo"};
        binds.Binds(host.ints.at("nav.tab"));
        host.page = Names[std::size_t(binds.page)];
    }
    // Ticks until the page is there, `ms` at most.
    bool Until(int page, int ms) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < end) {
            Tick();
            if (binds.page == page)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        return false;
    }
};

// The second screen hidden while a shop was open: when it comes back, the shop counts as open again only once a
// picture shows it. The page stays meanwhile: what hides a shop may only be its own question.
// Without a save there is nobody to help: the page of the foods does not open by itself, yet knows its shop.
void TestHidden() {
    ModuleRun m;
    CHECK(m.ext->on_action(m.inst, "logo_skip", 0) && m.Until(nav::Island, 1000));
    m.frame = Shop(Papers[0]);
    CHECK(!m.Until(nav::Shop, 3000) && m.binds.page == nav::Island);
    const auto live = [&](int ms) {
        bool any = false;
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < end) {
            m.Tick();
            any |= m.host.ints["shop.live"] != 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        return any;
    };
    CHECK(live(100));
    m.frame = Bytes(tlc::FrameBytes); // black: nothing anyone knows
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    CHECK(!live(1800) && m.binds.page == nav::Island);
    m.frame = Shop(Papers[0]);
    CHECK(live(1800) && m.host.ints["shop.live"] == 1);
}

// The witness: a state that comes back every few seconds does not use up its pictures.
void TestWitnessChoice() {
    using tlc::WitnessChoice;
    WitnessChoice choice;
    std::uint32_t seed = 3;
    const auto print = [&] { // never twice the same: a camera that moves
        WitnessChoice::Print p;
        for (auto& v : p)
            v = std::uint8_t((seed = seed * 1664525u + 1013904223u) >> 24);
        return p;
    };
    const auto still = print();
    std::int64_t us = 0;
    int kept = 0;
    for (int i = 0; i < 1000; ++i) // island, a blank, island... each always the same
        kept += choice.Keep({Screen::Island}, still, us += 5'000'000) + choice.Keep({Screen::Unknown}, still, us += 5'000'000);
    CHECK(kept == 2);
    for (int i = 0; i < 2000; ++i)
        for (const auto s : {Screen::Island, Screen::Unknown, Screen::XMenu, Screen::Residents, Screen::Wipe})
            kept += choice.Keep({s}, print(), us += 5'000'000);
    CHECK(kept <= WitnessChoice::PerSession - WitnessChoice::Reserved);
    int shops = 0;
    for (int i = 0; i < 100; ++i)
        shops += choice.Keep({Screen::ShopFood}, print(), us += 5'000'000);
    CHECK(shops == WitnessChoice::PerState && choice.Keep({Screen::Building}, print(), us += 1));
    CHECK(!choice.Keep({Screen::Building}, print(), us += 1)); // not two in a row
    CHECK(choice.Keep({Screen::Building}, print(), us += WitnessChoice::Between));
}

void TestModulePages() {
    {
        ModuleRun m;
        m.Tick(); // the logo's own number first, then the island at once
        CHECK(m.host.ints["nav.tab"] == nav::Logo && m.binds.page == nav::Logo);
        CHECK(m.ext->on_action(m.inst, "logo_skip", 0)); // no game here: there is no logo to wait for
        CHECK(m.Until(nav::Island, 100));
        m.Tick();
        CHECK(!m.ext->on_action(m.inst, "logo_skip", 0)); // it is over
        CHECK(m.host.ints["fx.ile"] == 255 && m.host.ints["fx.batir"] == 0 && m.host.ints["inv.fx"] == 0);
        // The game opens the editor: the page follows, and comes in by itself.
        m.frame = Building();
        CHECK(m.Until(nav::Build, 3000));
        CHECK(m.host.ints["fx.batir"] == 0); // hidden on the first picture of the page
        m.Tick();
        CHECK(m.host.ints["fx.batir"] > 0 && m.host.ints["fx.ile"] == 0);
        // One line for each change, nothing else in it.
        {
            std::scoped_lock lock{m.host.mutex};
            CHECK(std::ranges::count_if(m.host.log, [](const auto& l) { return l.starts_with("TLC context building after "); }) == 1);
        }
        // It ends: back where the player was. The icon does it too.
        m.frame = Hud();
        CHECK(m.Until(nav::Island, 4000));
        CHECK(m.ext->on_action(m.inst, "tab", nav::Relations) && m.Until(nav::Relations, 1000));
        CHECK(m.ext->on_action(m.inst, "open_build", 0) && m.Until(nav::Build, 1000));
        CHECK(!m.Until(nav::Island, 300) && m.binds.page == nav::Build);
        CHECK(m.ext->on_action(m.inst, "page_home", 0) && m.Until(nav::Relations, 1000));
        CHECK(!m.ext->on_action(m.inst, "place_shop", 0) && !m.ext->on_action(m.inst, "build_nothing", 0) && !m.ext->on_action(m.inst, "nothing", 0));
    }
    { // [DEBUT] no pictures for the logo: it waits for the island all the same, then goes at once
        ModuleRun m;
        CHECK(!m.Until(nav::Island, 4500));
        m.frame = Hud();
        CHECK(m.Until(nav::Island, 1200));
    }
    { // a host that does not give the picture: asked less and less, no page turns
        ModuleRun m;
        m.host.refuse = EDEN_DSMOD_TEXTURE_UNSUPPORTED;
        CHECK(!m.Until(nav::Build, 5000));
        CHECK(m.binds.page == nav::Logo && m.host.requests >= 4 && m.host.requests <= 8);
    }
}

} // namespace context_test

void TestContext() {
    std::puts("screens and pages");
    context_test::TestScreens();
    context_test::TestCaptures();
    context_test::TestFollow();
    context_test::TestShops();
    context_test::TestManual();
    context_test::TestLock();
    context_test::TestFinger();
    context_test::TestFuzz();
    context_test::TestModulePages();
    context_test::TestHidden();
    context_test::TestWitnessChoice();
}
