// SPDX-License-Identifier: GPL-3.0-or-later
// The page "dessin" (src/draw_page.*, src/draw_sight.*) in front of a simulated drawing screen. [DESSIN] owns this file.
// The simulation is ours, from the layouts and from what programs that press the same keys say: no capture exists yet.

namespace draw_test {

using tlc::Screen;
using tlc::brush::Mode;
using tlc::brush::Tile;
using PadKey = tlc::pad::Key;

struct Game {
    enum class At { Canvas, Bar, Panel, Dialog, Editor };
    At at = At::Canvas;
    bool simple = false, gone = false, deaf = false, blind = false; // blind: a highlight of a colour nobody reads
    int bar = 6, slot = 0, tool = 6, colour = 0; // where the highlight is, what is in use (the pen, the first colour)
    unsigned pale_rgb = 0xFFC97A; // [MII] the film of 2026-12-17 has FCCC99
    bool covered = false;         // [MII] a panel of options in front of the colours
    bool undo = true, redo = false, pale_select = true, makeup = false;
    int stroke = 0, undone = 0, dots = 0, settings = 0;
    std::vector<PadKey> pressed;
    std::vector<std::uint8_t> px = std::vector<std::uint8_t>(1920 * 1080 * 4);

    void Press(PadKey k) {
        pressed.push_back(k);
        if (gone || deaf)
            return;
        switch (k) {
        case PadKey::L: undone += at != At::Editor && undo; break;
        case PadKey::R: undone -= redo; break;
        case PadKey::X:
            if (at == At::Bar)
                at = At::Dialog, ++settings;
            else
                at = At::Bar, bar = tool;
            break;
        case PadKey::Y:
            if (at == At::Panel)
                at = At::Editor, ++settings;
            else
                at = At::Panel, slot = colour;
            break;
        case PadKey::Left: bar -= at == At::Bar && bar > 0; break;
        case PadKey::Right: bar += at == At::Bar && bar < 9; break;
        case PadKey::Up: slot -= at == At::Panel && slot > 0; break;
        case PadKey::Down: slot += at == At::Panel && slot < 8; break;
        case PadKey::A:
            if (at == At::Bar)
                tool = bar, at = At::Canvas;
            else if (at == At::Panel)
                colour = slot; // the hand stays there, as one of the programs says
            else
                ++dots; // a spot on the drawing, or worse in a dialog
            break;
        default: ++dots;
        }
    }
    void Box(int x0, int y0, int x1, int y1, unsigned rgb) {
        for (int y = std::max(0, y0); y < std::min(1080, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(1920, x1); ++x) {
                auto* p = &px[(std::size_t(y) * 1920 + std::size_t(x)) * 4];
                p[0] = std::uint8_t(rgb >> 16), p[1] = std::uint8_t(rgb >> 8), p[2] = std::uint8_t(rgb), p[3] = 255;
            }
    }
    unsigned Colour(bool active, bool aimed, bool pale = false) const {
        return pale ? pale_rgb : active ? 0xFF8000u : aimed ? blind ? 0x60C0FFu : 0xFFE98Au : 0xFFFFFFu;
    }
    void Draw() {
        Box(0, 0, 1920, 1080, 0xFFF3CD);
        if (gone)
            return;
        Box(576, 230, 1344, 998, 0xFFFFFF);
        if (makeup) // the face under the drawing
            Box(660, 260, 1260, 960, 0xF2C8A0), Box(800, 560, 860, 590, 0x301810), Box(1060, 560, 1120, 590, 0x301810);
        Box(600, 300, 600 + stroke, 306, 0x000000);
        Box(0, 0, 1920, 170, 0xFFB800);
        Box(32, 34, 152, 154, Colour(false, false, !undo));
        Box(161, 34, 281, 154, Colour(false, false, !redo));
        static constexpr std::array X{408, 528, 649, 769, 889, 1010, 1131, 1252, 1373, 1494};
        static constexpr std::array Light{681, 801, 922, 1043};
        for (int i = 0; i < (simple ? 4 : 10); ++i) {
            if (makeup && i == 3) // supposed: one tool left out
                continue;
            const int x = simple ? Light[std::size_t(i)] : X[std::size_t(i)];
            Box(x - 60, 33, x + 60, 153, Colour(tool == i, at == At::Bar && bar == i, !simple && i == 1 && pale_select));
            Box(x - 30, 63, x + 26, 120, 0x002240);
        }
        if (simple)
            return Box(1122, 23, 1374, 163, 0xFFFFFF);
        if (covered)
            return Box(1500, 180, 1920, 1068, 0xFFF3CD);
        Box(1759, 180, 1920, 1068, 0xFFC100);
        static constexpr std::array<unsigned, 9> Colours{0x000000, 0xFFFFFF, 0x804020, 0xE02020, 0xFF8000, 0x20A040, 0x2060E0, 0xF080B0, 0x808080};
        for (int i = 0; i < 9; ++i) {
            const int y = 249 + int(std::lround(93.75 * i));
            Box(1792, y - 47, 1902, y + 47, Colour(colour == i, at == At::Panel && slot == i));
            Box(1816, y - 24, 1876, y + 14, Colours[std::size_t(i)]);
        }
    }
};

struct Scene {
    Game game;
    tlc::DrawPage page;
    tlc::pad::Driver pad;
    page_test::Tick tick;
    tlc::pad::Picture seen;
    std::uint64_t sample = 0;
    std::optional<PadKey> down;
    int since = 40; // ticks since the last copy
    int stroke_speed = 0;

    Scene() { tick.driver = &pad; }
    void Run(int ticks) {
        for (int t = 0; t < ticks; ++t) {
            tick.Next();
            game.stroke = (game.stroke + stroke_speed) % 700;
            if (++since >= 33) { // two copies a second at most
                since = 0;
                game.Draw();
                seen = {tlc::ScreenOf({game.px.data(), 1}).screen, ++sample, tick.now - 30'000};
                page.Look(game.px.data(), seen.sample, seen.asked_at);
                page.Aim(seen);
            }
            page.Publish(tick);
            pad.Step(tick.now, seen);
            if (pad.Down() && pad.Down() != down)
                game.Press(*pad.Down());
            down = pad.Down();
        }
    }
    bool Act(const char* name, int which) { return pad.Touched(tlc::pad::Owner::Draw), page.Act(tick, name, which); }
    int Count(PadKey k) const { return int(std::ranges::count(game.pressed, k)); }
    std::string State(const char* name) { return tick.texts[name].substr(0, tick.texts[name].find('#')); }
};

// The same in the whole module: its copies of the picture, its threads, the keys it publishes for the host.
struct Whole {
    context_test::ModuleRun m;
    Game game;
    bool drawing = false; // the hand above never stops
    std::optional<PadKey> down;
    std::vector<PadKey> keys;

    Whole() { m.ext->on_action(m.inst, "logo_skip", 0); }
    void Show() { game.Draw(), m.frame = game.px; }
    void Run(int ms) {
        using Clock = std::chrono::steady_clock;
        const auto end = Clock::now() + std::chrono::milliseconds(ms);
        for (auto stroke = Clock::now(); Clock::now() < end; std::this_thread::sleep_for(std::chrono::milliseconds(8))) {
            m.Tick();
            std::optional<PadKey> now;
            int held = 0;
            for (int k = 0; k < int(PadKey::Count); ++k)
                if (m.host.ints.contains(tlc::pad::NameOf(PadKey(k)).bind) && m.host.ints[tlc::pad::NameOf(PadKey(k)).bind])
                    now = PadKey(k), ++held;
            CHECK(held <= 1);
            if (now && now != down)
                keys.push_back(*now), game.Press(*now), Show();
            down = now;
            if (drawing && Clock::now() - stroke > std::chrono::milliseconds(120))
                stroke = Clock::now(), game.stroke = (game.stroke + 50) % 700, Show();
        }
    }
    bool Open() {
        Show();
        for (int i = 0; i < 60 && m.binds.page != tlc::nav::Draw; ++i)
            Run(100);
        Run(1500);
        return m.binds.page == tlc::nav::Draw && m.host.ints["draw.tools"] == 1;
    }
    bool Act(const char* name, int which) { return m.ext->on_action(m.inst, name, which) != 0; }
    int Count(PadKey k) const { return int(std::ranges::count(keys, k)); }
    // Plus, Minus, B and all that this page has no use for.
    bool Clean() const {
        return game.dots == 0 && std::ranges::all_of(keys, [](auto k) {
                   return k == PadKey::L || k == PadKey::R || k == PadKey::X || k == PadKey::Y || k == PadKey::A || k == PadKey::Up ||
                          k == PadKey::Down || k == PadKey::Left || k == PadKey::Right;
               });
    }
};
void TestWhole() {
    { // a tool, a colour: one A each, the highlight seen there first; nothing before the touch
        Whole w;
        CHECK(w.Open() && w.keys.empty());
        CHECK(w.Act("draw_tool", 8));
        w.Run(6000);
        CHECK(w.game.tool == 8 && w.Count(PadKey::A) == 1 && w.Clean());
        CHECK(w.Act("draw_slot", 2));
        w.Run(6000);
        CHECK(w.game.colour == 2 && w.Count(PadKey::A) == 2 && w.game.settings == 0 && w.Clean());
        // the hand above is drawing: no tool is reached for; "undo", asked for by a finger, is one key and opens nothing
        w.keys.clear(), w.drawing = true;
        w.Run(1500);
        CHECK(w.Act("draw_tool", 5));
        w.Run(4000);
        CHECK(w.keys.empty() && w.game.tool == 8);
        CHECK(w.Act("draw_past", 0));
        w.Run(800);
        CHECK(w.keys == std::vector{PadKey::L});
        // a stroke begins on the way
        w.keys.clear(), w.drawing = false;
        w.Run(2000);
        CHECK(w.Act("draw_tool", 0));
        w.Run(150);
        w.drawing = true;
        w.Run(4000);
        CHECK(w.Count(PadKey::A) == 0 && w.game.tool == 8 && w.Clean());
    }
    for (const bool blind : {true, false}) { // the highlight cannot be read, or does not follow the cross: no A
        Whole w;
        w.game.blind = blind;
        if (!blind)
            w.game.at = Game::At::Bar, w.game.bar = 7, w.game.deaf = true;
        CHECK(w.Open());
        for (const int tool : {7, 5, 9}) {
            CHECK(w.Act("draw_tool", tool));
            w.Run(3500);
        }
        CHECK(w.Act("draw_slot", 4));
        w.Run(3500);
        CHECK(!w.keys.empty() && w.Count(PadKey::A) == 0 && w.game.tool == 6 && w.game.colour == 0 && w.Clean());
    }
    { // fingers everywhere, strokes now and then, the player's hand in the game's menus: still no key but those
        Whole w;
        CHECK(w.Open());
        std::uint32_t seed = 11;
        const auto next = [&](std::uint32_t n) { return int((seed = seed * 1664525u + 1013904223u) >> 16) % int(n); };
        for (int i = 0; i < 60; ++i) {
            w.drawing = next(4) == 0;
            w.Act(std::array{"draw_tool", "draw_slot", "draw_past"}[std::size_t(next(3))], next(10));
            w.Run(80 + next(900));
        }
        CHECK(w.Clean());
        w.game.gone = true, w.drawing = false, w.Show();
        w.Run(3500);
        w.keys.clear();
        CHECK(!w.Act("draw_tool", 3) && !w.Act("draw_past", 0));
        w.Run(500);
        CHECK(w.keys.empty());
    }
}

void Run() {
    { // what is read, and that the page opens by itself
        Scene s;
        s.Run(80);
        const auto& seen = s.page.Seen();
        CHECK(s.seen.screen == Screen::Drawing && seen.mode == Mode::Artist && seen.Active(false) == 6 && seen.Active(true) == 0);
        CHECK(!seen.Aimed(false) && seen.tools[1] == Tile::Pale && seen.undo == Tile::Plain && seen.redo == Tile::Pale);
        CHECK(seen.colours[3] == 0xE02020u);
        const auto claim = tlc::nav::ClaimOf(Screen::Drawing, 1);
        CHECK(claim && claim->page == tlc::nav::Draw && tlc::nav::ScreenOfContext(claim->kind) == Screen::Drawing);
        CHECK(s.State("draw.t6") == "module:tlc:draw:tool:6:3" && s.State("draw.t1") == "module:tlc:draw:tool:1:4");
        CHECK(s.State("draw.s3") == "module:tlc:draw:slot:e02020:1" && s.State("draw.p1") == "module:tlc:draw:past:1:4");
        CHECK(s.game.pressed.empty()); // nothing without a touch
    }
    { // every tool from every other, the colours too: never a spot on the drawing, never a tool's settings
        Scene s;
        s.Run(80);
        int ticks = 0;
        for (const int t : {7, 5, 9, 0, 6, 2, 3, 8, 4}) {
            CHECK(s.Act("draw_tool", t));
            int n = 0;
            for (; s.game.tool != t && n < 400; ++n)
                s.Run(1);
            ticks = std::max(ticks, n);
            CHECK(s.game.tool == t);
            s.Run(90);
            CHECK(!s.pad.Busy() && s.page.Seen().Active(false) == std::size_t(t));
        }
        for (const int c : {3, 8, 0, 1}) {
            CHECK(s.Act("draw_slot", c));
            s.Run(300);
            CHECK(s.game.colour == c && !s.pad.Busy());
        }
        CHECK(s.Act("draw_tool", 6));
        s.Run(300);
        CHECK(s.game.tool == 6 && s.game.dots == 0 && s.game.settings == 0);
        std::printf("drawing: a tool in %.1f s at most\n", ticks / 60.);
    }
    { // [MII] as filmed: another pale, and the bar that stays lit under a panel, where nothing is pressed
        Scene s;
        s.game.pale_rgb = 0xFCCC99;
        s.Run(80);
        CHECK(s.seen.screen == Screen::Drawing && s.page.Seen().redo == Tile::Pale && s.page.Seen().tools[1] == Tile::Pale);
        s.game.covered = true;
        s.Run(80);
        CHECK(!s.Act("draw_tool", 7) && !s.Act("draw_past", 0) && !s.Act("draw_slot", 2));
        s.Run(60);
        CHECK(s.game.pressed.empty());
        s.game.covered = false;
        s.Run(80);
        CHECK(s.Act("draw_tool", 7));
        s.Run(300);
        CHECK(s.game.tool == 7);
    }
    { // the make-up of a Mii: the same screen, over a face
        Scene s;
        s.game.makeup = true;
        s.Run(80);
        CHECK(s.seen.screen == Screen::Drawing && s.page.Seen().mode == Mode::Artist && !s.Act("draw_tool", 3));
        CHECK(s.Act("draw_tool", 7));
        s.Run(300);
        CHECK(s.Act("draw_slot", 4));
        s.Run(300);
        CHECK(s.game.tool == 7 && s.game.colour == 4 && s.game.dots == 0 && s.game.settings == 0);
    }
    { // in use already: nothing is pressed; not allowed, out of range: refused
        Scene s;
        s.Run(80);
        CHECK(s.Act("draw_tool", 6) && !s.Act("draw_tool", 1) && !s.Act("draw_tool", 10) && !s.Act("draw_tool", -1) && !s.Act("draw_slot", 9));
        CHECK(!s.Act("draw_past", 1) && !s.Act("draw_past", 2)); // "redo" is pale
        s.Run(100);
        CHECK(s.game.pressed.empty());
    }
    { // undo at once, several in a row, under a stroke too
        Scene s;
        s.Run(80);
        s.stroke_speed = 8;
        s.Run(60);
        CHECK(s.Act("draw_past", 0));
        s.Run(3);
        CHECK(s.Count(PadKey::L) == 1);
        CHECK(s.Act("draw_past", 0) && s.Act("draw_past", 0));
        s.Run(60);
        CHECK(s.game.undone == 3 && s.game.pressed.size() == 3);
    }
    { // a stroke under way: a tool waits for its end; it never ends: nothing is pressed
        Scene s;
        s.Run(80);
        s.stroke_speed = 8;
        s.Run(60);
        CHECK(s.Act("draw_tool", 7));
        s.Run(70);
        CHECK(s.game.pressed.empty() && s.pad.Busy());
        s.stroke_speed = 0;
        s.Run(300);
        CHECK(s.game.tool == 7);
        s.game.pressed.clear();
        s.stroke_speed = 8;
        s.Run(60);
        CHECK(s.Act("draw_tool", 5));
        s.Run(300);
        CHECK(s.game.pressed.empty() && !s.pad.Busy());
    }
    { // a stroke begins while the tool is being reached: no A
        Scene s;
        s.Run(80);
        CHECK(s.Act("draw_tool", 9));
        s.Run(10);
        s.stroke_speed = 12;
        s.Run(300);
        CHECK(s.Count(PadKey::A) == 0 && !s.pad.Busy());
    }
    { // the hand was in the bar already: X opens settings, where A is never pressed, nor X again
        Scene s;
        s.game.at = Game::At::Bar, s.game.bar = 6;
        s.Run(80);
        CHECK(s.Act("draw_tool", 7));
        s.Run(300);
        CHECK(s.game.settings == 1 && s.Count(PadKey::A) == 0 && s.Count(PadKey::X) == 1 && s.game.dots == 0);
        s.game.at = Game::At::Bar; // the player closed them; after a plan cut short, the cross goes first
        s.game.pressed.clear();
        s.Run(40);
        CHECK(s.Act("draw_tool", 7));
        s.Run(300);
        CHECK(s.game.tool == 7 && s.Count(PadKey::X) == 0 && s.game.dots == 0);
    }
    { // the highlight is on the tool, but does not answer (something is open in front): no A
        Scene s;
        s.game.at = Game::At::Bar, s.game.bar = 7, s.game.deaf = true;
        s.Run(80);
        CHECK(s.Act("draw_tool", 7));
        s.Run(500);
        CHECK(s.Count(PadKey::A) == 0 && !s.pad.Busy());
    }
    { // it is there and answers: one aside, back, A
        Scene s;
        s.game.at = Game::At::Bar, s.game.bar = 7;
        s.Run(80);
        CHECK(s.Act("draw_tool", 7));
        s.Run(300);
        CHECK(s.game.tool == 7 && s.Count(PadKey::X) == 0 && s.Count(PadKey::A) == 1);
    }
    { // another screen in the middle: everything stops, and the page allows nothing more
        Scene s;
        s.Run(80);
        CHECK(s.Act("draw_tool", 0));
        s.Run(20);
        s.game.gone = true;
        const auto before = s.game.pressed.size();
        s.Run(200);
        CHECK(s.Count(PadKey::A) == 0 && !s.pad.Busy() && s.game.pressed.size() <= before + 3);
        CHECK(!s.Act("draw_tool", 5) && !s.Act("draw_past", 0) && s.State("draw.t0") == "module:tlc:draw:tool:0:4");
    }
    { // the simple mode: undo and redo only, until it has been filmed
        Scene s;
        s.game.simple = true, s.game.tool = 2;
        s.Run(80);
        CHECK(s.page.Seen().mode == Mode::Simple && s.page.Seen().Active(false) == std::size_t(tlc::brush::Tool::Pen));
        CHECK(s.tick.ints["draw.tools"] == 0 && s.tick.ints["draw.slots"] == 0 && s.tick.ints["draw.past"] == 1);
        CHECK(!s.Act("draw_tool", 7) && !s.Act("draw_slot", 1) && s.Act("draw_past", 0));
        s.Run(60);
        CHECK(s.game.undone == 1);
    }
    { // an unlikely A: the driver itself refuses it on the plain drawing screen
        tlc::pad::Driver pad;
        CHECK(!pad.Start(tlc::pad::Owner::Draw, 1, 1, {tlc::pad::Tap(PadKey::A, tlc::pad::In(Screen::Drawing))}));
        CHECK(pad.Start(tlc::pad::Owner::Draw, 1, 1, {tlc::pad::Tap(PadKey::A, tlc::pad::In(Screen::DrawAimed))}));
    }
    TestWhole();
}

} // namespace draw_test
