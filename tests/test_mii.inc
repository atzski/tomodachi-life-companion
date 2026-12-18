// SPDX-License-Identifier: GPL-3.0-or-later
// The page "mii" (src/mii_page.*, src/mii_sight.*) in front of a simulated editor. [MII] owns this file.
// The simulation: places from the layouts, the column and the hand as filmed.

namespace mii_test {

using tlc::Screen;
using tlc::mii::Mode;

struct Game {
    enum class At { Column, List, Side, Palette };
    At at = At::Column;
    int part = 0, row = 0, column = 0; // the part that is open, where the hand is
    bool hand = false, gone = false, undo = false, palette = false, nature = false;
    bool blind = false;                            // the highlight of the buttons has a colour nobody reads
    std::array<int, 5> value{{10, 3, 3, 3, 3}};    // of the five adjustments
    std::vector<std::uint8_t> px = std::vector<std::uint8_t>(1920 * 1080 * 4);

    bool HasPad() const { return part >= 2 && part <= 7; }
    void Box(int x0, int y0, int x1, int y1, unsigned rgb) {
        for (int y = std::max(0, y0); y < std::min(1080, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(1920, x1); ++x) {
                auto* p = &px[(std::size_t(y) * 1920 + std::size_t(x)) * 4];
                p[0] = std::uint8_t(rgb >> 16), p[1] = std::uint8_t(rgb >> 8), p[2] = std::uint8_t(rgb), p[3] = 255;
            }
    }
    static unsigned Skin(int i) { return 0x402010u + unsigned(i) * 0x0A0906u; }
    static unsigned Cell(int i) { return unsigned(i % 10 * 25) << 16 | unsigned(i / 10 * 25) << 8 | 0x40u; }
    void Draw() {
        Box(0, 0, 1920, 1080, 0xFFF3CD);
        if (gone)
            return;
        if (nature) {
            static constexpr std::array<unsigned, 8> Steps{0x73D291, 0x8BE4A6, 0xA9EEBE, 0xC3EED0, 0xFFCE99, 0xFFBF76, 0xFEAF56, 0xFFA238};
            for (int t = 0; t < 5; ++t)
                for (int s = 0; s < 8; ++s)
                    Box(1056 + 74 * s, 190 + 120 * t, 1116 + 74 * s, 250 + 120 * t, s == t + 1 ? 0xFE5800 : Steps[std::size_t(s)]);
            return;
        }
        Box(0, 0, 108, 1080, 0xFFC100);
        for (int i = 0; i < 10; ++i) {
            const int y = 132 + 94 * i;
            if (i == part)
                Box(12, y - 45, 106, y + 45, 0xFFF0C8);
            Box(44, y - 12, 80, y + 12, i == part || (hand && at == At::Column && i == row) ? 0xFF8000 : 0xFFF0C8);
        }
        Box(300, 300, 600, 900, 0xF0C0A0 + unsigned(value[0]) * 0x100); // the face
        if (part == 3)
            Box(776, 112, 832, 132, 0xFF8000);
        Box(590, 33, 630, 73, undo ? 0x002240 : 0xE7DAB6);
        for (int i = 0; HasPad() && i < 10; ++i) {
            const int x = i % 2 ? 1833 : 1701, y = 430 + 100 * (i / 2) + (i > 1);
            const bool pale = (i == 0 && value[0] <= 0) || (i == 1 && value[0] >= 18) || (part == 5 && i / 2 == 2);
            Box(x - 60, y - 44, x + 60, y + 44,
                pale ? 0xFEE9B1 : hand && at == At::Side && row * 2 + column == i ? blind ? 0x60C0FF : 0xFFB44D : 0xFFFFFF);
            Box(x - 14, y - 14, x + 14, y + 14, 0x002240);
        }
        for (int i = 0; part == 0 && i < 14; ++i)
            Box(1713 + 108 * (i % 2) - 44, 399 + 102 * (i / 2) - 40, 1713 + 108 * (i % 2) + 44, 399 + 102 * (i / 2) + 40, Skin(i));
        if (palette) {
            Box(1000, 120, 1900, 1040, 0xFFF8ED);
            for (int i = 0; i < 100; ++i)
                Box(1058 + 86 * (i % 10) - 32, 187 + 88 * (i / 10) - 32, 1058 + 86 * (i % 10) + 32, 187 + 88 * (i / 10) + 32, Cell(i));
        }
        if (!hand)
            return;
        const int x = palette ? 1076 + 86 * column : at == At::Column ? 72 : at == At::List ? 888 + 154 * column : (column ? 1833 : 1701) + 20;
        const int y = palette ? 215 + 88 * row : at == At::Column ? 160 + 94 * row : at == At::List ? 364 : HasPad() ? 458 + 100 * row : 427 + 102 * row;
        // A hand of our own, with the places where the reader wants white and dark.
        static constexpr std::array<std::array<int, 2>, 12> White{{{36, 14}, {44, -8}, {58, 12}, {24, 32}, {44, 32}, {22, 14}, {46, 6}, {48, 20}, {34, 26}, {36, 0}, {28, 6}, {54, 2}}};
        static constexpr std::array<std::array<int, 2>, 16> Dark{{{62, 2}, {48, 38}, {14, 16}, {32, -12}, {2, -8}, {24, 40}, {62, 22}, {50, -12}, {16, 0}, {4, 6}, {36, 42}, {22, 24}, {28, -2}, {10, 26}, {40, -16}, {56, -6}}};
        for (const auto& d : Dark)
            Box(x + d[0], y + d[1], x + d[0] + 2, y + d[1] + 2, 0x101010);
        for (const auto& w : White)
            Box(x + w[0], y + w[1], x + w[0] + 2, y + w[1] + 2, 0xFFFFFF);
    }
};

struct Scene {
    Game game;
    tlc::MiiPage page;
    page_test::Tick tick;
    std::uint64_t sample = 0;
    void Run(int copies) {
        for (int i = 0; i < copies; ++i) {
            game.Draw();
            page.Look(game.px.data(), ++sample, tick.now);
            tick.context.screen = tlc::ScreenOf({game.px.data(), 1}).screen;
            for (int t = 0; t < 33; ++t)
                tick.Next(), page.Publish(tick);
        }
    }
    std::string State(const char* name) { return tick.texts[name].substr(0, tick.texts[name].find('#')); }
};

void Run() {
    Scene s;
    s.Run(3);
    CHECK(s.page.Seen().mode == Mode::Face && s.page.Seen().part == 0u && s.tick.ints["editor.parts"] == 1);
    const auto claim = tlc::nav::ClaimOf(Screen::MiiEditor, 1);
    CHECK(claim && claim->page == tlc::nav::Mii && tlc::nav::ScreenOfContext(claim->kind) == Screen::MiiEditor);
    CHECK(s.State("editor.t0") == "module:tlc:editor:part:0:1" && s.State("editor.t4") == "module:tlc:editor:part:4:0");
    CHECK(s.State("editor.side").starts_with("module:tlc:editor:types:") && s.State("editor.side").ends_with(":00000"));
    for (int p = 0; p < 10; ++p) {
        s.game.part = p;
        s.Run(2);
        for (int i = 0; i < 10; ++i)
            CHECK(s.State(("editor.t" + std::to_string(i)).c_str()).back() == (i == p ? '1' : '0'));
    }
    s.game.palette = true; // it covers the column: the part stays the one that was open
    s.Run(2);
    CHECK(s.page.Seen().mode == Mode::Palette && s.tick.ints["editor.parts"] == 1 && s.State("editor.t9").back() == '1');
    s.game.palette = false, s.game.nature = true;
    s.Run(2);
    CHECK(s.page.Seen().mode == Mode::Nature && s.tick.ints["editor.parts"] == 0 && s.State("editor.side").ends_with(":23456"));
    // The settings as the game has them: since the editor opened, for the part that is open.
    s.game.nature = false, s.game.part = 2;
    tlc::live::Editing now{true, {}};
    now.face[0] = 9, now.face[122] = 10, now.face[121] = 4;
    s.Run(2);
    CHECK(s.tick.ints["editor.has_steps"] == 0);
    s.page.Live(now), now.face[122] = 7, now.face[121] = 3, s.page.Live(now), s.Run(2);
    CHECK(s.tick.ints["editor.has_steps"] == 1 && s.State("editor.steps") == "module:tlc:editor:steps:3,-1,0,0,0,");
    s.game.part = 4, s.Run(2);
    CHECK(s.State("editor.steps") == "module:tlc:editor:steps:0,x,x,0,x,");
    s.page.Live(std::nullopt), s.game.part = 2, s.Run(2); // not read: what was true stays
    CHECK(s.State("editor.steps") == "module:tlc:editor:steps:3,-1,0,0,0,");
    now.face[0] = 8, s.page.Live(now), s.Run(2); // another Mii
    CHECK(s.State("editor.steps") == "module:tlc:editor:steps:0,0,0,0,0,");
    s.game.part = 1, s.Run(2); // the hair has none
    CHECK(s.tick.ints["editor.has_steps"] == 0);
    s.game.part = 2, s.page.Live(tlc::live::Editing{}), s.Run(2);
    CHECK(s.tick.ints["editor.has_steps"] == 0);
    for (const char* action : {"editor_part", "editor_cell", "editor_undo", "editor_types"}) // nothing to touch
        CHECK(!s.page.Act(s.tick, action, 0));
}

} // namespace mii_test
