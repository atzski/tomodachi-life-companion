// SPDX-License-Identifier: GPL-3.0-or-later
#include "loading_icon.h"

#include <cmath>
#include <numbers>

#include "canvas.h"

namespace tlc::loading {

float Petal(int petal, int frame) {
    // Its keys: 0 at 8, 235 at 18, 0 at 28, 0 at 38, and so on, flat at each; a petal is 4 frames before the last.
    const int f = ((frame - 8 + 4 * petal) % 30 + 30) % 30;
    if (f >= 20)
        return 0;
    const float t = float(f < 10 ? f : 20 - f) / 10;
    return 235 * t * t * (3 - 2 * t);
}

std::optional<Picture> Icon::Draw(const GameArt& art, const RomReader& read, std::size_t picture) {
    if (picture >= std::size_t(Pictures))
        return std::nullopt;
    if (masks_.empty())
        if (auto masks = LayoutMasks(read, "Common_LoadingIcon_00", {"IconLoading_00^s", "IconLoading_01^s"}))
            masks_ = std::move(*masks);
    if (masks_.size() != 2)
        return std::nullopt;
    GameArt::Canvas c{art, Side, Side};
    constexpr float K = Side / 68.f, W = 25 * 0.9f * K, H = 20 * 0.9f * K, Out = 25 * K, Middle = Side / 2.f;
    for (int petal = 0; petal < 8; ++petal) {
        const float alpha = Petal(petal, int(picture) * Step) / 255;
        if (alpha <= 0)
            continue;
        // The layout turns them one after the other by 45 degrees, the other way round from a clock.
        const float a = float(petal) * std::numbers::pi_v<float> / 4, cos = std::cos(a), sin = std::sin(a);
        const auto lay = [&](const Mask& mask, draw::Colour colour) {
            c.Paint(0, 0, Side, Side, [&, colour](float x, float y, draw::Colour& out) {
                float sum = 0;
                for (int j = 0; j < 3; ++j)
                    for (int i = 0; i < 3; ++i) {
                        const float dx = x - Middle + float(i - 1) / 3, dy = y - Middle + float(j - 1) / 3;
                        const float u = (cos * dx - sin * dy) / W + 0.5f, v = (sin * dx + cos * dy + Out) / H + 0.5f;
                        if (u >= 0 && v >= 0 && u <= 1 && v <= 1)
                            sum += mask.At(u * float(mask.width), v * float(mask.height));
                    }
                out = colour;
                return sum / 9;
            });
        };
        // Ours: white in the game, over a dark screen; our page is white there, so the yellow of its background.
        auto yellow = draw::Raw(255, 193, 0);
        yellow.a = alpha;
        lay(masks_[1], {0, 0, 0, alpha * 100 / 255});
        lay(masks_[0], yellow);
    }
    return c.Finish();
}

} // namespace tlc::loading
