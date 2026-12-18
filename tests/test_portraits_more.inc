// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. save_dir and romfs may be null.
// More than six residents. The game's list does not scroll: it shows pages of twelve, two rows of six
// (Menu_ResidentList_00: L_Tum_00-06, L_MiiMovePos_00-11, L_PageIndicator_00), and slides from one
// page to the next with the ZL and ZR buttons. Fourteen residents: twelve, then two.
// All drawings are ours; only their places and colours come from the game (docs/ASSETS.md).

// The menu's wavy band behind the bottom of the list (Common_MenuBG_00 P_Wave_00): its top went from
// y 812 to 884 on the copies. `pattern`: a few pixels of its #FED05A pattern, kept away from x 0-400.
void MoreBand(FakeList& l, int phase, bool pattern) {
    for (int x = 0; x < tlc::FrameWidth; ++x) {
        const int t = (x + phase) % 300, top = 812 + (t < 150 ? t : 300 - t) * 60 / 150;
        l.Rect(x, top, 1, 1, 255, 205, 60); // its soft edge, between the two yellows
        l.Rect(x, top + 1, 1, tlc::FrameHeight - top - 1, 255, 217, 120);
        if (pattern && x > 400 && x % 23 == 0)
            l.Rect(x, top + 6, 1, 3, 254, 208, 90);
    }
}

// A name with soft edges, its lowest ink 163 px under the portrait's centre (164 on the copies). The red
// of a pixel of ink depends on its cover only; green and blue on what is behind too.
void MoreName(FakeList& l, int cx, int cy) {
    for (int y = cy + 128; y <= cy + 163; ++y)
        for (int x = cx - 40; x <= cx + 40; ++x) {
            const bool edge = x == cx - 40 || x == cx + 40 || y == cy + 128 || y == cy + 163;
            auto* p = &l.frame[(std::size_t(y) * tlc::FrameWidth + std::size_t(x)) * 4];
            const int r = edge ? 140 : 0;
            p[1] = std::uint8_t(edge ? (p[1] + 34) / 2 : 34);
            p[2] = std::uint8_t(edge ? (p[2] + 64) / 2 : 64);
            p[0] = std::uint8_t(r);
        }
}

// Our own arrows where the game's page-turn arrows can be: ZL as drawn, ZR mirrored, a light chevron
// with a dark shadow, rows `from` to `to` of 128, inside the boxes of src/portraits.cpp.
void MoreArrows(FakeList& l, int from, int to) {
    for (int v = std::max(from, 1); v <= std::min(to, 126); ++v) {
        const int u = 63 - std::abs(v - 64) * 62 / 63;
        for (int k = -6; k <= 4; ++k) {
            const int light[3]{255, 250, 236}, dark[3]{110, 84, 0};
            const int* colour = k <= 2 ? light : dark;
            l.Rect(100 + u + k, 465 + v, 1, 1, colour[0], colour[1], colour[2]);
            l.Rect(1819 - u - k, 465 + v, 1, 1, colour[0], colour[1], colour[2]);
        }
    }
}

std::size_t MoreCount(const std::vector<tlc::Tile>& tiles, int x, int y) {
    return std::size_t(std::ranges::count_if(tiles, [&](const tlc::Tile& t) { return t.x == x && t.y == y; }));
}

const tlc::Tile* MoreFind(const std::vector<tlc::Tile>& tiles, int x, int y) {
    const auto it = std::ranges::find_if(tiles, [&](const tlc::Tile& t) { return t.x == x && t.y == y; });
    return it == tiles.end() ? nullptr : &*it;
}

void TestPortraitsMore(const char* save_dir, const char* romfs) {
    (void)save_dir;
    (void)romfs;
    const auto page = [](int residents, int selected, bool band, int phase) {
        FakeList l;
        if (band)
            MoreBand(l, phase, true);
        for (int i = 0; i < residents; ++i) {
            l.Resident(i % 6, i < 6 ? 301 : 661, i % 6 + 1, i == selected);
            MoreName(l, 230 + 292 * (i % 6) + 60, i < 6 ? 301 : 661);
        }
        return l;
    };

    // First page of fourteen: both rows, the second over the band; the hand on the tenth.
    const auto first = page(12, 9, true, 0);
    CHECK(tlc::MayBeResidentList(first.frame.data()));
    const auto tiles = tlc::FindPortraits(first.frame.data());
    CHECK(tiles.size() == 11);
    for (int i = 0; i < 12; ++i)
        CHECK(MoreCount(tiles, 230 + 292 * (i % 6), i < 6 ? 301 : 661) == (i == 9 ? 0u : 1u));
    for (const auto& t : tiles) {
        CHECK(t.portrait.width == tlc::PortraitSize && t.name.r.size() == 280u * 54);
        const auto& p = t.portrait.rgba;
        CHECK(p[(118 * 237 + 118) * 4] == 40 * ((t.x - 230) / 292 + 1)); // its own face
        CHECK(std::size_t(std::ranges::count(t.name.r, 255)) >= 20u * 20 * std::size_t((t.x - 230) / 292 + 1));
    }

    // The second row's names read the same over the band, wherever its wave is: the same as on a
    // plain list, and the same from one copy to the next (the module waits for two equal copies).
    const auto plain = tlc::FindPortraits(page(12, 9, false, 0).frame.data());
    const auto moved = tlc::FindPortraits(page(12, 9, true, 137).frame.data());
    CHECK(plain.size() == 11 && moved.size() == 11);
    for (int column = 0; column < 6; ++column) {
        const auto* a = MoreFind(tiles, 230 + 292 * column, 661);
        const auto* b = MoreFind(plain, 230 + 292 * column, 661);
        const auto* c = MoreFind(moved, 230 + 292 * column, 661);
        CHECK(column == 3 ? !a && !b && !c : a && b && c);
        if (a && b && c) {
            CHECK(a->name.r == b->name.r && a->name.r == c->name.r);
            CHECK(tlc::SamePortrait(a->portrait, b->portrait) && a->portrait.rgba == c->portrait.rgba);
            CHECK(std::ranges::count(a->name.r, 255) > 0 &&
                  std::ranges::any_of(a->name.r, [](std::uint8_t v) { return v > 0 && v < 255; }));
        }
    }
    // The band's pattern in a name's place is no ink (its red is 254): at most two levels.
    {
        FakeList l;
        MoreBand(l, 0, true);
        l.Resident(4, 661, 5);
        MoreName(l, 1398 + 60, 661);
        FakeList m;
        MoreBand(m, 0, false);
        m.Resident(4, 661, 5);
        MoreName(m, 1398 + 60, 661);
        const auto x = tlc::FindPortraits(l.frame.data()), y = tlc::FindPortraits(m.frame.data());
        CHECK(x.size() == 1 && y.size() == 1);
        if (x.size() == 1 && y.size() == 1)
            for (std::size_t i = 0; i < x[0].name.r.size(); ++i)
                CHECK(std::abs(x[0].name.r[i] - y[0].name.r[i]) <= 2);
    }

    // The page slides away: half of it out of the screen, nothing.
    {
        auto half = page(12, -1, true, 0);
        const std::size_t row = std::size_t(tlc::FrameWidth) * 4, shift = 960 * 4;
        for (int y = 0; y < tlc::FrameHeight; ++y) {
            auto* line = half.frame.data() + std::size_t(y) * row;
            std::memmove(line, line + shift, row - shift);
        }
        half.Rect(960, 0, 960, 812, 255, 193, 0);
        CHECK(tlc::FindPortraits(half.frame.data()).empty());
    }

    // The page-turn buttons of a list of two pages. Arrows over the corners of the second row's first
    // and last portraits: those two wait, the others are taken.
    {
        auto l = page(12, -1, true, 0);
        CHECK(tlc::FindPortraits(l.frame.data()).size() == 12);
        MoreArrows(l, 1, 126);
        l.Rect(49, 520, 40, 40, 0, 34, 64); // over the place the list's probe had before
        CHECK(tlc::MayBeResidentList(l.frame.data()));
        const auto seen = tlc::FindPortraits(l.frame.data());
        CHECK(seen.size() == 10 && !MoreFind(seen, 230, 661) && !MoreFind(seen, 1690, 661));
    }
    // Arrows shown, not over a portrait: everything.
    {
        auto l = page(12, -1, true, 0);
        MoreArrows(l, 13, 77);
        CHECK(tlc::FindPortraits(l.frame.data()).size() == 12);
        // Without arrows, hair in that corner is the portrait's; with them, it cannot be told apart.
        auto hair = page(12, -1, true, 0);
        hair.Rect(120, 550, 10, 10, 60, 30, 10);
        const auto all = tlc::FindPortraits(hair.frame.data());
        CHECK(all.size() == 12 && MoreFind(all, 230, 661));
        MoreArrows(hair, 13, 77);
        CHECK(!MoreFind(tlc::FindPortraits(hair.frame.data()), 230, 661));
    }
    // Second page: two residents. The arrows' shadow under the first name is no ink of the name.
    {
        auto l = page(2, -1, true, 0);
        const auto before = tlc::FindPortraits(l.frame.data());
        MoreArrows(l, 1, 126);
        const auto after = tlc::FindPortraits(l.frame.data());
        CHECK(before.size() == 2 && after.size() == 2);
        if (before.size() == 2 && after.size() == 2)
            for (std::size_t i = 0; i < 2; ++i) {
                CHECK(after[i].x == before[i].x && after[i].y == 301);
                CHECK(after[i].name.r == before[i].name.r && after[i].portrait.rgba == before[i].portrait.rgba);
            }
        // The same frame read without the rule would have the shadow in it.
        std::size_t shadow = 0;
        for (int y = 466; y <= 476; ++y)
            for (int x = 90; x <= 168; ++x)
                shadow += l.frame[(std::size_t(y) * tlc::FrameWidth + std::size_t(x)) * 4] < 200;
        CHECK(shadow > 0);
    }
    // Something else than the list in the gap, away from the buttons: the list is read as before.
    {
        auto l = page(12, -1, true, 0);
        l.Rect(600, 500, 40, 30, 255, 255, 255);
        CHECK(tlc::FindPortraits(l.frame.data()).size() == 12);
    }
}
