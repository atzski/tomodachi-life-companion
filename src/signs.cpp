// SPDX-License-Identifier: GPL-3.0-or-later
#include "signs.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include "canvas.h"

namespace tlc::signs {
namespace {

// Panes N_<kind>_0n and P_<kind>_0n: where the stroke is (y up), its turn, its size at each of the three lengths.
struct Stroke {
    float x, y, turn, width;
    std::array<float, Drawings> high;
    std::size_t texture;
};
constexpr Stroke Accident[]{{-40, -3, 35, 32, {81.4f, 81.34f, 71.95f}, 0},
                            {-13, 3, 15, 32, {71, 87.35f, 63.44f}, 0},
                            {10, 3, -15, 32, {77.62f, 77.34f, 74.41f}, 0},
                            {38, -3, -35, 32, {65.81f, 85.67f, 59.2f}, 0}};
constexpr Stroke Invitation[]{{-70, 21.2f, 30, 40, {70 * .7f, 90 * .7f, 80 * .7f}, 0},
                              {-25, 35, 10, 40, {78 * .8f, 84 * .8f, 81.85f * .8f}, 0},
                              {25, 30, -15, 40, {84 * .8f, 76 * .8f, 58 * .8f}, 0},
                              {70, 20, -30, 40, {74 * .7f, 64 * .7f, 90 * .7f}, 1}};
constexpr Stroke MiniGame[]{{-60, 21.2f, 30, 40, {70 * .7f, 90 * .7f, 80 * .7f}, 0},
                            {0, 35, 0, 40, {78 * .8f, 84 * .8f, 81.85f * .8f}, 0},
                            {60, 20, -30, 40, {84 * .8f, 76 * .8f, 58 * .8f}, 1}};

} // namespace

std::string KeyOf(HeadSign kind, int drawing) { return SignKey + std::to_string(int(kind)) + ':' + std::to_string(drawing); }

std::optional<Picture> Draw(const GameArt& art, const RomReader& read, std::string_view key) {
    const std::string_view prefix{SignKey};
    if (!key.starts_with(prefix) || key.size() != prefix.size() + 3 || key[prefix.size() + 1] != ':')
        return std::nullopt;
    const int kind = key[prefix.size()] - '0', drawing = key.back() - '0';
    if (kind < int(HeadSign::MiniGame) || kind > int(HeadSign::Invitation) || drawing < 0 || drawing >= Drawings)
        return std::nullopt;
    // The colours of the material, dark to light by the first channel of the mask, the shape being the second; then those
    // of the corners, top and bottom.
    struct Look {
        std::span<const Stroke> strokes;
        std::vector<std::string> textures;
        draw::Colour dark, light, top, bottom;
    };
    const auto look = kind == int(HeadSign::Accident)
                          ? Look{Accident, {"EffAccident_00^t"}, draw::Raw(100, 49, 255), draw::Raw(207, 50, 255), draw::White, draw::White}
                      : kind == int(HeadSign::Invitation)
                          ? Look{Invitation, {"EffectInvitation_00^t", "EffectInvitation_01^t"}, draw::Raw(255, 50, 0), draw::Raw(255, 230, 40),
                                 draw::White, draw::Raw(255, 226, 183)}
                          : Look{MiniGame, {"EffectMinigame_00^t", "EffectMinigame_01^t"}, draw::Raw(0, 128, 0), draw::Raw(165, 255, 165),
                                 draw::Raw(80, 255, 0), draw::White};
    const auto masks = LayoutMasks(read, "Common_MiiAttention_00", look.textures);
    if (!masks)
        return std::nullopt;
    constexpr float Units = 200, K = Side / Units, Foot = Side - 48 * K; // the foot of the layout: the lowest stroke ends 45 below
    GameArt::Canvas c{art, Side, Side};
    for (const auto& s : look.strokes) {
        const auto& m = (*masks)[s.texture];
        const bool shape = !m.g.empty();
        const float turn = s.turn * std::numbers::pi_v<float> / 180, cosine = std::cos(turn), sine = std::sin(turn);
        const float high = s.high[std::size_t(drawing)];
        c.Paint(0, 0, Side, Side, [&](float px, float py, draw::Colour& out) {
            float cover = 0, tone = 0, down = 0;
            constexpr int N = 4;
            for (int j = 0; j < N; ++j)
                for (int i = 0; i < N; ++i) {
                    const float x = (px + (float(i) + .5f) / N - .5f - Side / 2.f) / K - s.x, y = (Foot - (py + (float(j) + .5f) / N - .5f)) / K - s.y;
                    const float u = (x * cosine + y * sine) / s.width + .5f, v = .5f - (y * cosine - x * sine) / high; // unturned, y down
                    if (u < 0 || v < 0 || u >= 1 || v >= 1)
                        continue;
                    const float a = m.At(u * float(m.width), v * float(m.height), shape);
                    cover += a, tone += a * (shape ? m.At(u * float(m.width), v * float(m.height)) : 1.f), down += a * v;
                }
            if (cover <= 0)
                return 0.f;
            const auto colour = draw::Mix(look.dark, look.light, tone / cover), tint = draw::Mix(look.top, look.bottom, down / cover);
            out = {colour.r * tint.r, colour.g * tint.g, colour.b * tint.b, 1};
            return cover / (N * N);
        });
    }
    return c.Finish();
}

} // namespace tlc::signs
