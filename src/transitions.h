// SPDX-License-Identifier: GPL-3.0-or-later
// Content transitions copied from the game's layouts: pure tables, no dependency on Eden.
// Opacity per frame (60 frames per second) of the game's own curves, from the keys of the RomFS
// animations (cubic Hermite, slopes per frame, as GameArt's Curve), rounded to the nearest:
// - ListSwitchOut / ListSwitchIn: the content of the menus that use our tab bar
//   (Button_CategoryText_00: MiiEditor_VoiceBase_00, UGCEditor_DlgColor_00); 4 + 6 frames.
// - Menu_Item_00 ListSwitchOut / ListSwitchIn (N_ListInOut_00): the page of things; 4 + 6 frames.
// - ProfIn: the entrance of the resident's sheet; 10 frames.
// The host tints a widget with tint_colors[value of tint_bind] (mod_ui_widget_state.cpp:92-99):
// "ui.fx" publishes the opacity itself, 0 to 255, and tools/build.py gives every content image of the
// manifest a table of 256 tints (inject_fx). The cards' own fades multiply with it: Mul(a, b).
// The other curves (cards, balloons, relations...) are in motion.h.
// sample only reads these tables; nothing is computed at 60 Hz.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace tlc::fx {

// One key of a curve, as in the game's .bflan: frame, value, slope per frame.
struct Key {
    double frame, value, slope;
};
// The keys, kept to check the tables (tests/test_transitions.inc).
inline constexpr std::array<Key, 2> TabOutKeys{{{0, 255, 0}, {4, 0, -63.75}}};
inline constexpr std::array<Key, 2> TabInKeys{{{0, 0, 42.5}, {6, 255, 0}}};
inline constexpr std::array<Key, 2> ItemsOutKeys{{{0, 255, 0}, {4, 0, 0}}};
inline constexpr std::array<Key, 2> ItemsInKeys{{{0, 0, 0}, {6, 255, 0}}};
inline constexpr std::array<Key, 2> ProfInKeys{{{0, 0, 0}, {10, 255, 0}}};

// Opacity at frames 0..N (index = frame since the start of the curve).
inline constexpr std::array<std::uint8_t, 5> TabOut{255, 227, 159, 76, 0};
inline constexpr std::array<std::uint8_t, 7> TabIn{0, 48, 104, 159, 208, 242, 255};
inline constexpr std::array<std::uint8_t, 5> ItemsOut{255, 215, 128, 40, 0};
inline constexpr std::array<std::uint8_t, 7> ItemsIn{0, 19, 66, 128, 189, 236, 255};
inline constexpr std::array<std::uint8_t, 11> ProfIn{0, 7, 27, 55, 90, 128, 165, 200, 228, 248, 255};

// Last frame of a curve.
constexpr int Frames(std::span<const std::uint8_t> curve) {
    return int(curve.size()) - 1;
}
// Opacity of a curve at a frame; before its start the first value, after its end the last one.
constexpr std::uint8_t At(std::span<const std::uint8_t> curve, int frame) {
    return curve[std::size_t(std::clamp(frame, 0, Frames(curve)))];
}
// Product of two opacities, rounded to the nearest (255 is odd: never a half).
constexpr std::uint8_t Mul(std::uint8_t a, std::uint8_t b) {
    return std::uint8_t((unsigned(a) * b + 127) / 255);
}
// The opacity of what does not move ("ui.fx", "<card>.fx").
inline constexpr int FxOpaque = 255;

// Value of the game's curve (cubic Hermite between keys), to check the tables.
constexpr double Hermite(std::span<const Key> keys, double t) {
    if (t <= keys.front().frame)
        return keys.front().value;
    for (std::size_t i = 1; i < keys.size(); ++i) {
        const Key &a = keys[i - 1], &b = keys[i];
        if (t >= b.frame)
            continue;
        const double d = b.frame - a.frame, s = (t - a.frame) / d, s2 = s * s, s3 = s2 * s;
        return a.value * (2 * s3 - 3 * s2 + 1) + a.slope * d * (s3 - 2 * s2 + s) + b.value * (3 * s2 - 2 * s3) +
               b.slope * d * (s3 - s2);
    }
    return keys.back().value;
}

static_assert(At(TabOut, -1) == 255 && At(TabOut, 99) == 0 && Mul(255, 7) == 7 && Mul(128, 128) == 64);

} // namespace tlc::fx
