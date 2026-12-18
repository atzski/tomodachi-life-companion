// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The content transitions
// (src/transitions.h): each table is the game's curve frame by frame. The other curves: test_motion.inc.
// transitions.h is included at the top of test_main.cpp, outside the namespace.

void TestTransitions() {
    namespace fx = tlc::fx;
    const auto same = [](std::span<const fx::Key> keys, std::span<const std::uint8_t> table) {
        if (table.size() != std::size_t(keys.back().frame) + 1)
            return false;
        for (int f = 0; f <= fx::Frames(table); ++f)
            if (int(fx::Hermite(keys, f) + 0.5) != table[std::size_t(f)])
                return false;
        return true;
    };
    CHECK(same(fx::TabOutKeys, fx::TabOut));
    CHECK(same(fx::TabInKeys, fx::TabIn));
    CHECK(same(fx::ItemsOutKeys, fx::ItemsOut));
    CHECK(same(fx::ItemsInKeys, fx::ItemsIn));
    CHECK(same(fx::ProfInKeys, fx::ProfIn));
    // The values of the plan, frame by frame (out: frames 0 to 4; in: frames 1 to 6).
    CHECK((fx::TabOut == std::array<std::uint8_t, 5>{255, 227, 159, 76, 0}));
    CHECK((fx::TabIn == std::array<std::uint8_t, 7>{0, 48, 104, 159, 208, 242, 255}));
    CHECK((fx::ItemsOut == std::array<std::uint8_t, 5>{255, 215, 128, 40, 0}));
    CHECK((fx::ItemsIn == std::array<std::uint8_t, 7>{0, 19, 66, 128, 189, 236, 255}));
    CHECK(fx::Frames(fx::TabOut) == 4 && fx::Frames(fx::TabIn) == 6 && fx::Frames(fx::ProfIn) == 10);
    // Out ends where in starts: the content is never seen at two opacities at once.
    CHECK(fx::At(fx::TabOut, 4) == 0 && fx::At(fx::TabIn, 0) == 0 && fx::At(fx::TabIn, 6) == 255);
    CHECK(fx::At(fx::TabIn, -3) == 0 && fx::At(fx::TabIn, 50) == 255 && fx::At(fx::ItemsOut, 2) == 128);

    // The module publishes the opacity itself: what does not move is the last of the 256 tints.
    CHECK(fx::FxOpaque == 255 && fx::Mul(255, 255) == fx::FxOpaque && fx::Mul(255, 7) == 7);
    CHECK(fx::Mul(0, 255) == 0 && fx::Mul(255, 255) == 255 && fx::Mul(227, 7) == 6);
}
