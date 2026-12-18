// SPDX-License-Identifier: GPL-3.0-or-later
// The pictures of the page "mii" (mii_page.h), on the asset worker.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "canvas.h"
#include "island.h"
#include "mii_page.h"

namespace tlc {
namespace {

using Canvas = GameArt::Canvas;

// A mask, `side` pixels for its longer side, four samples a pixel.
// `light`: the icon has two tones, the first channel between them, and its shape is the second.
void Mark(Canvas& c, const Mask& m, float cx, float cy, float side, const draw::Colour& colour, const draw::Colour* light = nullptr) {
    const float k = float(std::max(m.width, m.height)) / side, w = float(m.width) / k, h = float(m.height) / k;
    c.Paint(cx - w / 2, cy - h / 2, w, h, [&](float x, float y, draw::Colour& out) {
        float sum = 0, tone = 0;
        for (const float dy : {-.25f, .25f})
            for (const float dx : {-.25f, .25f}) {
                const float u = (x + dx - cx) * k + float(m.width) / 2, v = (y + dy - cy) * k + float(m.height) / 2;
                if (u >= 0 && v >= 0 && u < float(m.width) && v < float(m.height))
                    sum += m.At(u, v, light != nullptr), tone += m.At(u, v);
            }
        out = light ? draw::Mix(colour, *light, tone / 4) : colour;
        return sum / 4;
    });
}
const draw::Colour Orange = draw::Seen(0xFF8000); // in use

} // namespace

std::optional<Picture> MiiPage::Draw(const PageDraw& page, const std::string& rest) {
    const auto cut = rest.find(':');
    if (cut == std::string::npos)
        return std::nullopt;
    const auto kind = rest.substr(0, cut), what = rest.substr(cut + 1);
    const auto load = [&](std::vector<Mask>& into, const char* layout, const std::vector<std::string>& names) {
        if (into.empty())
            if (auto masks = LayoutMasks(page.Rom(), layout, names))
                into = std::move(*masks);
        return !into.empty();
    };
    const auto plate = [&] { return load(plate_, "Button_UETool_00", {"BtnUETool_00^s"}); };
    const auto& art = page.Art();

    if (kind == "part") {
        if (what.size() != 3 || what[0] < '0' || what[0] > '9' || what[2] < '0' || what[2] > '1' || !plate() ||
            !load(icons_, "MiiEditor_EditorSpace_00",
                  {"IconCatFace^s", "IconCatHair^s", "IconCatEyebrow^s", "IconCatEye^s", "IconCatNose^s", "IconCatMouth^s", "IconCatEar^s",
                   "IconCatGrasses^s", "IconCatFaceDeco^s", "IconCatFacePaint^s"}))
            return std::nullopt;
        constexpr int Side = 114;
        Canvas c{art, Side, Side};
        Mark(c, plate_[0], Side / 2.f, Side / 2.f + 3, Side - 6, draw::Shadow);
        Mark(c, plate_[0], Side / 2.f, Side / 2.f - 2, Side - 6, what[2] == '1' ? Orange : draw::White);
        Mark(c, icons_[std::size_t(what[0] - '0')], Side / 2.f, Side / 2.f - 3, 82, draw::Ink);
        return c.Finish();
    }
    if (kind == "steps") { // the game's own arrows; a setting that was moved is orange
        if (arrows_.empty()) {
            auto masks = LayoutMasks(page.Rom(), "MiiEditor_EditorSpace_00",
                                     {"MiiEditor_Icon_Adjust_Min_00^t", "MiiEditor_Icon_Adjust_Max_00^t", "MiiEditor_Icon_Adjust_Max_01^t",
                                      "MiiEditor_Icon_Adjust_Min_02^t", "MiiEditor_Icon_Adjust_Max_02^t", "MiiEditor_Icon_Adjust_Min_03^t",
                                      "MiiEditor_Icon_Adjust_Max_03^t", "MiiEditor_Icon_Adjust_Min_04^t", "MiiEditor_Icon_Adjust_Max_04^t"});
            auto own = LayoutMasks(page.Rom(), "Button_MEAdjust_00", {"MiiEditor_Icon_Adjust_Min_01^t"}); // the button's own
            if (!masks || !own)
                return std::nullopt;
            masks->insert(masks->begin() + 2, std::move((*own)[0]));
            arrows_ = std::move(*masks);
        }
        std::vector<std::pair<std::size_t, int>> moved;
        std::size_t at = 0;
        for (std::size_t r = 0; r < mii::PadRows; ++r) {
            const auto end = what.find(',', at);
            int steps = 0;
            if (end == std::string::npos)
                return std::nullopt;
            if (what[at] != 'x') {
                if (std::from_chars(what.data() + at, what.data() + end, steps).ptr != what.data() + end)
                    return std::nullopt;
                moved.emplace_back(r, steps);
            }
            at = end + 1;
        }
        Canvas c{art, StepsWidth, StepsHeight};
        constexpr float Tile = 196, Step = 216, High = StepsHeight - 8;
        float x = (StepsWidth - float(moved.size()) * Step + Step - Tile) / 2;
        for (const auto& [r, steps] : moved) {
            c.Box(art.CardCorner(), x, 6, Tile, High, draw::Shadow);
            c.Box(art.CardCorner(), x, 0, Tile, High, steps ? Orange : draw::White);
            const auto ink = steps ? draw::White : draw::Ink, grey = steps ? draw::Raw(255, 200, 150) : draw::Raw(99, 99, 99);
            const auto& arrow = arrows_[2 * r + (steps >= 0)];
            Mark(c, arrow, x + 56, High / 2, 90, ink, arrow.g.empty() ? nullptr : &grey);
            c.Text(x + 147, High / 2, (steps > 0 ? "+" : steps < 0 ? "-" : "") + std::to_string(std::abs(steps)), {.95f, ink}, 1, 84);
            x += Step;
        }
        return c.Finish();
    }
    // The sixteen personalities, and who has each on the island; the one that the settings above give is framed.
    const auto a = what.find(':');
    if (kind != "types" || a == std::string::npos || what.size() != a + 1 + mii::Traits)
        return std::nullopt;
    Canvas c{art, SideWidth, SideHeight};
    std::array<int, 4> now{};
    for (std::size_t i = 0; i < now.size(); ++i)
        now[i] = what[a + 1 + i] - '0';
    const bool read = std::ranges::all_of(now, [](int v) { return v >= 1 && v <= 8; });
    const auto current = read ? std::size_t(PersonalityOf(now)) : std::size_t{16};
    std::vector<Person> people;
    {
        std::scoped_lock lock{mutex_};
        people = people_;
    }
    const auto words = page.Words();
    constexpr float Wide = SideWidth / 4.f, High = SideHeight / 4.f;
    for (std::size_t t = 0; t < 16; ++t) {
        const auto look = LookOfType(t);
        const float x = float(t % 4) * Wide, y = float(t / 4) * High;
        c.Box(art.CardCorner(), x + 8, y + 14, Wide - 16, High - 16, draw::Shadow);
        if (t == current)
            c.Box(art.CardCorner(), x, y, Wide, High, Orange);
        c.Box(art.CardCorner(), x + 8, y + 8, Wide - 16, High - 16, look.light);
        if (words)
            if (const auto name = words->find(std::string("Character/Type16_") + look.label); name != words->end())
                c.Text(x + Wide / 2, y + 40, name->second, {.78f, draw::Ink}, 1, Wide - 40);
        std::vector<std::uint32_t> here;
        for (const auto& p : people)
            if (p.type == t)
                here.push_back(p.slot);
        constexpr std::size_t Most = 3;
        const auto n = std::min(here.size(), Most);
        const float left = x + Wide / 2 - (here.size() > Most ? 26.f : 0.f);
        for (std::size_t i = 0; i < n; ++i) {
            const float cx = left + (float(i) - float(n - 1) / 2) * 62;
            if (const auto* f = page.Face(here[i]))
                c.Portrait(*f, cx, y + 106, 76, 118.5f, 138, 190);
            else
                c.Portrait(Picture{1, 1, {255, 255, 255, 255}}, cx, y + 106, 54, .5f, .5f, 1);
        }
        if (here.size() > Most)
            c.Text(x + Wide - 22, y + 106, "+" + std::to_string(here.size() - Most), {.72f, draw::Ink}, 2, 60);
    }
    return c.Finish();
}

} // namespace tlc
