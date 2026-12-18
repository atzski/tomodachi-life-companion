// SPDX-License-Identifier: GPL-3.0-or-later
#include "portraits.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <utility>

namespace tlc {
namespace {

constexpr int Half = PortraitSize / 2;
constexpr int Columns = 6, FirstColumn = 230, ColumnStep = 292;
constexpr std::array<std::uint8_t, 3> Ground{255, 193, 0}; // the list's background
constexpr int Tolerance = 6;
// The light shape behind a portrait, 85 px left of its centre, where hair and faces do not reach:
// 164 or 167 px high, always ending 83 px under the centre; 182 or 183 for the selected resident.
constexpr int ProbeX = 85, MinRun = 160, MaxRun = 171, RunEnd = 83;
constexpr int NameTop = 122, NameHeight = 54, NameHalf = 140;
// The page-turn buttons (ZL, ZR) of a list of more than one page, twelve residents a page
// (Menu_ResidentList_00: L_ZL_00 and L_ZR_00 at x 110 and 1810, y 520, between the two rows).
// Their arrow and its shadow (Button_PageTurn_00, 65 x 128, 27 px aside, mirrored at -1.03 in
// _Variation, swinging 14 px in _Loop) stay in these boxes: masks above 8/255 from y 466 to 591.
struct Box {
    int left, right, top, bottom; // inclusive
};
constexpr std::array<Box, 2> PageButtons{{{49, 168, 466, 591}, {1749, 1868, 466, 591}}};
// Under the first row's names, over the second row: none of the residents is drawn there.
constexpr int GapTop = 478, GapBottom = 542;

struct Frame {
    const std::uint8_t* rgba;
    const std::uint8_t* At(int x, int y) const {
        return rgba + (std::size_t(y) * FrameWidth + std::size_t(x)) * 4;
    }
    template <class C>
    bool Is(int x, int y, const C& colour) const {
        const auto* p = At(x, y);
        for (int i = 0; i < 3; ++i)
            if (std::abs(p[i] - colour[i]) > Tolerance)
                return false;
        return true;
    }
};

// Between the two yellows: the smooth border of the light shape.
bool IsBackground(const std::uint8_t* p) {
    return p[0] >= 249 && p[2] <= 96 && std::abs(p[1] - (193 + p[2] * 15 / 90)) <= Tolerance;
}

// Every yellow of the list's own background: the list, the light shapes and underlines, and the wavy
// band of the menu's background under the list (Common_MenuBG_00 P_Wave_00, from y 812 on the
// copies): #FFD978 with a pattern of #FED05A, mixed with the list's yellow.
bool IsPage(const std::uint8_t* p) {
    return IsBackground(p) || (p[0] >= 249 && p[2] <= 126 && std::abs(p[1] - (193 + p[2] / 5)) <= Tolerance);
}

// How much of the dark ink (#002240) covers the yellow, from the red channel: every yellow behind a
// name has a red of 254 or 255, the ink 0, so a name reads the same over the band. The game blends in
// linear light; from the green channel, the names of the copies differ by 6/255 at most.
const std::array<std::uint8_t, 256>& InkTable() {
    static const auto table = [] {
        const auto linear = [](std::size_t v) { return std::pow((double(v) / 255 + 0.055) / 1.055, 2.4); };
        std::array<std::uint8_t, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            const double cover = (linear(254) - linear(i)) / (linear(254) - linear(0));
            t[i] = std::uint8_t(std::lround(255 * std::clamp(cover, 0.0, 1.0)));
        }
        return t;
    }();
    return table;
}

// The page-turn buttons of this frame: shown when something else than the list is in the gap.
struct Buttons {
    std::array<bool, PageButtons.size()> shown{};

    explicit Buttons(const Frame& f) {
        for (std::size_t b = 0; b < shown.size(); ++b)
            for (int y = GapTop; y <= GapBottom && !shown[b]; ++y)
                for (int x = PageButtons[b].left; x <= PageButtons[b].right && !shown[b]; ++x)
                    shown[b] = !IsPage(f.At(x, y));
    }
    bool Over(int x, int y) const {
        for (std::size_t b = 0; b < shown.size(); ++b) {
            const auto& box = PageButtons[b];
            if (shown[b] && x >= box.left && x <= box.right && y >= box.top && y <= box.bottom)
                return true;
        }
        return false;
    }
    // Something on the portrait where a button may draw: an arrow, or hair; it cannot be told apart.
    bool Cover(const Frame& f, int cx, int cy) const {
        for (std::size_t b = 0; b < shown.size(); ++b) {
            if (!shown[b])
                continue;
            const auto& box = PageButtons[b];
            for (int y = std::max(box.top, cy - Half); y <= std::min(box.bottom, cy - Half + PortraitSize - 1); ++y)
                for (int x = std::max(box.left, cx - Half); x <= std::min(box.right, cx - Half + PortraitSize - 1); ++x)
                    if (!IsPage(f.At(x, y)))
                        return true;
        }
        return false;
    }
};

// Under a shown button, a name has no ink: the lowest ink of a name, 164 px under the portrait's centre,
// is above the boxes for the first row.
Tile Cut(const Frame& f, const Buttons& buttons, int cx, int cy) {
    Tile t{cx, cy, {PortraitSize, PortraitSize, {}}, {}};
    t.portrait.rgba.resize(std::size_t(PortraitSize) * PortraitSize * 4);
    auto* to = t.portrait.rgba.data();
    for (int y = 0; y < PortraitSize; ++y) {
        for (int x = 0; x < PortraitSize; ++x, to += 4) {
            const auto* p = f.At(cx - Half + x, cy - Half + y);
            std::memcpy(to, IsBackground(p) ? PortraitGround : p, 3);
            to[3] = 255;
        }
    }
    t.name.width = 2 * NameHalf;
    t.name.height = NameHeight;
    for (int y = 0; y < NameHeight; ++y)
        for (int x = -NameHalf; x < NameHalf; ++x)
            t.name.r.push_back(buttons.Over(cx + x, cy + NameTop + y) ? 0
                                                                        : InkTable()[f.At(cx + x, cy + NameTop + y)[0]]);
    return t;
}

constexpr std::array<char, 8> Magic{'T', 'L', 'C', 'P', 'O', 'R', 'T', '1'};
constexpr std::size_t Pixels = std::size_t(PortraitSize) * PortraitSize;

std::filesystem::path FileOf(const std::filesystem::path& folder, std::uint64_t key) {
    char name[32];
    std::snprintf(name, sizeof name, "%016llx.portrait", static_cast<unsigned long long>(key));
    return folder / name;
}

} // namespace

bool MayBeResidentList(const std::uint8_t* rgba) {
    // Between the columns, beside them under the page-turn buttons, and a corner.
    const Frame f{rgba};
    return f.Is(60, 700, Ground) && f.Is(1860, 700, Ground) && f.Is(960, 600, Ground) && f.Is(20, 20, Ground);
}

std::vector<Tile> FindPortraits(const std::uint8_t* rgba) {
    std::vector<Tile> out;
    if (!MayBeResidentList(rgba))
        return out;
    const Frame f{rgba};
    const Buttons buttons{f};
    const auto page = [&](int x, int y) { return IsPage(f.At(x, y)) || buttons.Over(x, y); };
    for (int column = 0; column < Columns; ++column) {
        const int cx = FirstColumn + column * ColumnStep;
        int run = 0;
        for (int y = 0; y < FrameHeight; ++y) {
            if (f.Is(cx - ProbeX, y, PortraitGround)) {
                ++run;
                continue;
            }
            const int length = std::exchange(run, 0);
            if (length < MinRun || length > MaxRun)
                continue;
            const int cy = y - RunEnd;
            if (cy < Half || cy + NameTop + NameHeight >= FrameHeight)
                continue;
            // Something drawn over the list, or the bottom of the screen, also ends here.
            const bool clear = f.Is(cx - Half, cy - Half, Ground) && f.Is(cx - Half, cy + Half, Ground) &&
                               f.Is(cx + Half, cy + Half, Ground) &&
                               page(cx - NameHalf, cy + NameTop + NameHeight) &&
                               page(cx + NameHalf, cy + NameTop + NameHeight);
            if (clear && !buttons.Cover(f, cx, cy))
                out.push_back(Cut(f, buttons, cx, cy));
        }
    }
    return out;
}

bool SamePortrait(const Picture& a, const Picture& b) {
    if (a.width != b.width || a.height != b.height || a.rgba.size() != b.rgba.size())
        return false;
    std::size_t different = 0;
    for (std::size_t i = 0; i + 3 < a.rgba.size(); i += 4) {
        int most = 0;
        for (std::size_t k = 0; k < 3; ++k)
            most = std::max(most, std::abs(a.rgba[i + k] - b.rgba[i + k]));
        different += most > 24;
    }
    // Two copies of the same list differ by no pixel at all; a new mouth changes a few dozen.
    return different <= 10;
}

std::uint64_t PortraitHash(const Picture& portrait) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (const auto b : portrait.rgba)
        h = (h ^ b) * 0x100000001B3ull;
    return h;
}

bool SavePortrait(const std::filesystem::path& folder, std::uint64_t key, const Picture& portrait) {
    if (folder.empty() || portrait.rgba.size() != Pixels * 4)
        return false;
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const auto file = FileOf(folder, key);
    auto partial = file;
    partial += ".tmp"; // renamed once complete: a crash never leaves half a portrait
    {
        std::ofstream out{partial, std::ios::binary | std::ios::trunc};
        const auto hash = PortraitHash(portrait);
        out.write(Magic.data(), std::streamsize(Magic.size()));
        out.write(reinterpret_cast<const char*>(&hash), sizeof hash);
        std::vector<char> rgb;
        rgb.reserve(Pixels * 3);
        for (std::size_t i = 0; i < portrait.rgba.size(); ++i)
            if (i % 4 != 3)
                rgb.push_back(char(portrait.rgba[i]));
        out.write(rgb.data(), std::streamsize(rgb.size()));
        out.close();
        if (!out) {
            std::filesystem::remove(partial, error);
            return false;
        }
    }
    std::filesystem::rename(partial, file, error);
    return !error;
}

std::optional<Picture> LoadPortrait(const std::filesystem::path& folder, std::uint64_t key) {
    if (folder.empty())
        return std::nullopt;
    std::ifstream in{FileOf(folder, key), std::ios::binary};
    std::array<char, 8> magic{};
    std::uint64_t hash = 0;
    std::vector<char> rgb(Pixels * 3);
    if (!in.read(magic.data(), std::streamsize(magic.size())) || magic != Magic ||
        !in.read(reinterpret_cast<char*>(&hash), sizeof hash) || !in.read(rgb.data(), std::streamsize(rgb.size())))
        return std::nullopt;
    Picture out{PortraitSize, PortraitSize, {}};
    out.rgba.reserve(Pixels * 4);
    for (std::size_t i = 0; i < rgb.size(); ++i) {
        out.rgba.push_back(std::uint8_t(rgb[i]));
        if (i % 3 == 2)
            out.rgba.push_back(255);
    }
    if (PortraitHash(out) != hash)
        return std::nullopt;
    return out;
}

} // namespace tlc
