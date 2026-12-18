// SPDX-License-Identifier: GPL-3.0-or-later
#include "relations.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>

namespace tlc {
namespace {

constexpr float Pi = std::numbers::pi_v<float>;
// Sizes a face may have around the middle, largest first. Ours: the game draws its small groups of
// residents at 205 px (Island_RelationGraphMulti_00, 256 x 0.8) and the rows of its ranking at 154.
constexpr std::array<float, 17> Sizes{144, 128, 114, 102, 92, 82, 74, 66, 60, 54, 48, 44, 40, 36, 32, 28, 24};
// One ring, where no link runs under a face, as long as its faces are at least this large.
constexpr float OneRing = 66;
// Words under the names while they have room; beyond, the colours are explained apart.
constexpr std::size_t WordsBelow = 8;
constexpr float Margin = 12, Gap = 4; // the margin holds the orange ring
constexpr std::size_t MaxRings = 8;
constexpr int Offsets = 24; // tried for each outer ring
constexpr float Flat = 1.6f; // the widest ring, in heights

// The middle is larger than the faces around; alone inside one ring, it keeps a good size.
float MiddleSize(float d, std::size_t rings) {
    return std::min(184.f, std::max(1.35f * d, rings == 1 ? 150.f : 0.f));
}

struct Box {
    float x0, y0, x1, y1;
    bool Meets(const Box& o) const {
        return x0 < o.x1 + Gap && o.x0 < x1 + Gap && y0 < o.y1 + Gap && o.y0 < y1 + Gap;
    }
};
float HalfName(float d) {
    return RelationNameWidth(d) / 2;
}
Box BoxOf(const RelationNode& n, float label) {
    const float half = HalfName(n.diameter);
    return {n.x - half, n.y - n.diameter / 2, n.x + half, n.y + n.diameter / 2 + label};
}

// Room a face and its name need along an ellipse, in faces: two boxes `w` x `h` side by side on it
// touch when they are w apart where it runs flat, h apart where it runs upright.
struct Track {
    std::array<float, 721> cost{}; // from the top, in faces
    float cx, cy, rx, ry;
    static constexpr int Steps = 720;
    static float Angle(int i) {
        return -Pi / 2 + 2 * Pi * float(i) / Steps;
    }
    std::pair<float, float> At(float t) const {
        return {cx + rx * std::cos(t), cy + ry * std::sin(t)};
    }
    Track(float x, float y, float a, float b, float w, float h) : cx{x}, cy{y}, rx{a}, ry{b} {
        for (int i = 1; i <= Steps; ++i) {
            const auto [x0, y0] = At(Angle(i - 1));
            const auto [x1, y1] = At(Angle(i));
            const float dx = std::fabs(x1 - x0), dy = std::fabs(y1 - y0), len = std::hypot(dx, dy);
            const float need = std::min(dx > 0 ? w * len / dx : 1e9f, dy > 0 ? h * len / dy : 1e9f);
            cost[std::size_t(i)] = cost[std::size_t(i - 1)] + len / need;
        }
    }
    // Faces that fit: a little less than the room along it, as two faces sit on a chord, not an arc.
    float Faces() const {
        return std::floor(0.95f * cost.back());
    }
    // `count` points at equal room from each other, the first `offset` of a step after the top.
    std::vector<std::pair<float, float>> Points(std::size_t count, float offset) const {
        std::vector<std::pair<float, float>> out;
        for (std::size_t j = 0; j < count; ++j) {
            const float s = std::fmod((float(j) + offset) / float(count), 1.f) * cost.back();
            const auto i = std::size_t(std::upper_bound(cost.begin(), cost.end(), s) - cost.begin());
            const std::size_t k = std::clamp<std::size_t>(i, 1, Steps);
            const float part = (s - cost[k - 1]) / std::max(cost[k] - cost[k - 1], 1e-6f);
            out.push_back(At(Angle(int(k - 1)) + part * 2 * Pi / Steps));
        }
        return out;
    }
};

// How far the link from the middle to `to` passes from the face `n`: negative when it runs under it.
float Clearance(const RelationNode& middle, const RelationNode& to, const RelationNode& n) {
    const float dx = to.x - middle.x, dy = to.y - middle.y, len2 = std::max(dx * dx + dy * dy, 1e-6f);
    const float t = std::clamp(((n.x - middle.x) * dx + (n.y - middle.y) * dy) / len2, 0.f, 1.f);
    return std::hypot(n.x - middle.x - t * dx, n.y - middle.y - t * dy) - n.diameter / 2;
}

// The faces of `count` ties on `rings` rings with faces of `d`, in the first `height` px of the field;
// nothing when they do not fit.
std::optional<RelationLayout> Try(std::size_t count, float d, std::size_t rings, float height) {
    RelationLayout out;
    out.rings = rings;
    out.words_below = rings == 1 && count > 0 && count <= WordsBelow;
    out.label = RelationLabelRoom(d, out.words_below);
    const float mid = count ? MiddleSize(d, rings) : 196;
    const float cx = FieldX + FieldWidth / 2, cy = std::round(FieldY + (height - out.label) / 2);
    out.middle = {cx, cy, mid};
    const Box middle_box = BoxOf(out.middle, RelationLabelRoom(mid));
    if (count == 0)
        return out;
    const float ry_max = (height - out.label) / 2 - d / 2 - Margin;
    const float rx_max = std::min(FieldWidth / 2 - HalfName(d) - Margin, Flat * ry_max);
    // Rings from the outside in; the inner one keeps clear of the middle. Two rings are a face and its
    // name apart in any direction (the diagonal of their box), whatever their angles.
    const float box_w = 2 * HalfName(d) + 2 * Gap, box_h = d + out.label + 2 * Gap;
    const float step = std::hypot(box_w, box_h);
    const float ry_in = ry_max - float(rings - 1) * step;
    if (ry_in < mid / 2 + RelationLabelRoom(mid) + d / 2 + 2 * Gap && rings > 1)
        return std::nullopt;
    // How many each ring holds: its share of the room of all, the inner ones served first, so that
    // no ring is full and the outer faces can sit between the inner ones.
    std::vector<Track> tracks;
    std::vector<std::size_t> share;
    float room = 0;
    for (std::size_t k = 0; k < rings; ++k) {
        const float ry = ry_in + float(k) * step, rx = rx_max * ry / ry_max;
        tracks.emplace_back(cx, cy, rx, ry, box_w, box_h);
        room += tracks.back().Faces();
    }
    if (room < float(count))
        return std::nullopt;
    std::size_t given = 0;
    for (const auto& t : tracks) {
        share.push_back(std::size_t(float(count) * t.Faces() / room));
        given += share.back();
    }
    for (std::size_t k = 0; given < count; k = (k + 1) % rings) {
        if (float(share[k]) + 1 <= tracks[k].Faces()) {
            ++share[k];
            ++given;
        }
    }
    std::vector<Box> boxes;
    for (std::size_t k = 0; k < rings; ++k) {
        const std::size_t m = share[k];
        if (m == 0)
            continue;
        const int tries = out.around.empty() ? 1 : Offsets;
        std::optional<std::vector<RelationNode>> best;
        float best_clear = -1e9f;
        for (int o = 0; o < tries; ++o) {
            // The inner ring is symmetric: a face on top when it holds an odd number, one alone on the right.
            const float offset = !out.around.empty() ? float(o) / Offsets : m == 1 ? 0.25f : m % 2 ? 0.f : 0.5f;
            std::vector<RelationNode> ring;
            for (const auto& [x, y] : tracks[k].Points(m, offset))
                ring.push_back({std::round(x), std::round(y), d}); // whole pixels: the faces that move land on them
            bool fits = true;
            for (std::size_t i = 0; i < ring.size() && fits; ++i) {
                const Box b = BoxOf(ring[i], out.label);
                fits = !b.Meets(middle_box) && b.x0 >= FieldX && b.x1 <= FieldX + FieldWidth && b.y0 >= FieldY &&
                       b.y1 <= FieldY + height;
                // In order along the ring: the faces next to it, the last one next to the first.
                for (std::size_t j = i >= 2 ? i - 2 : 0; j < i && fits; ++j)
                    fits = !b.Meets(BoxOf(ring[j], out.label));
                if (i + 1 == ring.size() && i >= 2)
                    fits = fits && !b.Meets(BoxOf(ring[0], out.label)) && !b.Meets(BoxOf(ring[1], out.label));
                for (const auto& inner : boxes)
                    fits = fits && !b.Meets(inner);
            }
            if (!fits)
                continue;
            float clear = 1e9f;
            for (const auto& n : ring)
                for (const auto& inner : out.around)
                    clear = std::min(clear, Clearance(out.middle, n, inner));
            if (!best || clear > best_clear) {
                best = std::move(ring);
                best_clear = clear;
            }
        }
        if (!best)
            return std::nullopt;
        for (const auto& n : *best) {
            out.around.push_back(n);
            boxes.push_back(BoxOf(n, out.label));
        }
    }
    return out;
}

} // namespace

float RelationNameScale(float diameter) {
    return std::clamp(0.55f * diameter / 144, 0.42f, 0.6f);
}
// About seven letters of 20 px, fewer under the smallest faces.
float RelationNameWidth(float diameter) {
    return 2 * std::max(0.65f * diameter, 44 * std::min(1.f, diameter / 40));
}
float RelationLabelRoom(float diameter, bool word) {
    return 6 + (word ? 2.3f : 1.25f) * 48 * RelationNameScale(diameter);
}

RelationLayout LayOutRelations(std::size_t count) {
    for (const bool docked : {true, false}) {
        if (docked && count > DockedTies)
            continue;
        for (const float d : Sizes) {
            if (d < OneRing)
                break;
            for (std::size_t rings = 1; rings <= (docked ? 2u : 1u); ++rings)
                if (auto layout = Try(count, d, rings, docked ? DockedHeight : FieldHeight)) {
                    layout->docked = docked;
                    return std::move(*layout);
                }
        }
    }
    for (const float d : Sizes)
        for (std::size_t rings = 2; rings <= MaxRings; ++rings)
            if (auto layout = Try(count, d, rings, FieldHeight))
                return std::move(*layout);
    // More than a save can hold (69 ties): the smallest faces, overlapping.
    RelationLayout out;
    const float d = Sizes.back();
    out.label = RelationLabelRoom(d);
    out.middle = {FieldX + FieldWidth / 2, FieldY + (FieldHeight - out.label) / 2, MiddleSize(d, 1)};
    out.rings = 1;
    const float ry = (FieldHeight - out.label) / 2 - d / 2 - Margin, rx = FieldWidth / 2 - HalfName(d) - Margin;
    for (const auto& [x, y] : Track{out.middle.x, out.middle.y, rx, ry, 1, 1}.Points(count, 0))
        out.around.push_back({x, y, d});
    return out;
}

std::pair<float, float> RelationLinkEnd(const RelationLayout& layout, std::size_t i, float name, float word) {
    const auto &mid = layout.middle, &n = layout.around[i];
    const float dx = n.x - mid.x, dy = n.y - mid.y, top = n.y + n.diameter / 2, bottom = top + layout.label;
    float end = 1; // the part of the link that is drawn
    const auto stop = [&](float half, float y0, float y1) {
        float from = 0, to = 1; // the part inside this line of words
        const auto cut = [&](float at, float d, float low, float high) {
            if (d == 0) {
                to = at > low && at < high ? to : -1;
                return;
            }
            from = std::max(from, std::min((low - at) / d, (high - at) / d));
            to = std::min(to, std::max((low - at) / d, (high - at) / d));
        };
        cut(mid.x, dx, n.x - half, n.x + half);
        cut(mid.y, dy, y0, y1);
        if (from < to)
            end = std::min(end, from);
    };
    const float line = std::min(top + RelationLabelRoom(n.diameter), bottom);
    stop(name, top, line);
    if (line < bottom)
        stop(word, line, bottom);
    return {mid.x + end * dx, mid.y + end * dy};
}

float RelationLinkStart(const RelationLayout& layout, std::size_t i, float name) {
    const auto &mid = layout.middle, &n = layout.around[i];
    const float dx = std::fabs(n.x - mid.x), dy = n.y - mid.y, full = std::hypot(dx, dy);
    if (dy <= 0)
        return 0;
    const float top = mid.diameter / 2, low = top + RelationLabelRoom(mid.diameter);
    if (top / dy * dx >= name) // beside it
        return 0;
    return low / dy * dx < name ? low / dy * full : name / dx * full; // out by the bottom, or by the side
}

RelationCloud RelationCloudOf(const RelationNode& n) {
    const float k = std::clamp(n.diameter / 120, 0.6f, 1.f);
    const float over = n.diameter >= 150 ? 6 : 30; // the middle has words just above it, the faces around (144 at most) do not
    return {std::max({FieldY + 2, n.y - n.diameter / 2 - over * k, n.y - RelationFaceSide / 2.f + 1}), 38 * k};
}

RelationBadge RelationBadgeOf(const RelationNode& n, bool cloud) {
    const float k = std::clamp(n.diameter / 120, 0.45f, 1.f), w = 130 * k, h = 40 * k;
    if (cloud)
        return {n.x - w / 2, n.y + n.diameter / 2 - 0.8f * h, w, h, k};
    return {n.x - w / 2, std::max(FieldY + 4, n.y - n.diameter / 2 - h / 2), w, h, k};
}

std::size_t RelationAt(const RelationLayout& layout, float x, float y, float slop) {
    std::size_t found = SIZE_MAX;
    float nearest = 1e9f;
    const auto look = [&](const RelationNode& n, float label, std::size_t index) {
        const float far = std::hypot(x - n.x, y - n.y);
        const bool on_name = std::fabs(x - n.x) <= HalfName(n.diameter) && y >= n.y && y <= n.y + n.diameter / 2 + label;
        if ((far <= n.diameter / 2 + 8 || on_name) && far < nearest) {
            nearest = far;
            found = index;
        }
    };
    for (std::size_t i = 0; i < layout.around.size(); ++i)
        look(layout.around[i], layout.label, i);
    look(layout.middle, RelationLabelRoom(layout.middle.diameter), layout.around.size());
    if (found != SIZE_MAX)
        return found;
    // Near a face: never the one in the middle, which leaves the page.
    nearest = std::min(slop, std::hypot(x - layout.middle.x, y - layout.middle.y) - layout.middle.diameter / 2);
    for (std::size_t i = 0; i < layout.around.size(); ++i) {
        const auto& n = layout.around[i];
        if (const float far = std::hypot(x - n.x, y - n.y) - n.diameter / 2; far <= nearest) {
            nearest = far;
            found = i;
        }
    }
    return found;
}

Love LoveOf(const Bond& b) {
    if (b.social == Relation::Other || b.social == Relation::Lover || b.social == Relation::Couple)
        return Love::None;
    return Love(int(b.loves.value_or(false)) + 2 * int(b.loved.value_or(false)));
}

Relation ShownTie(const Bond& b) {
    return b.social != Relation::Other ? b.social : b.kin;
}

const Bond* TieTo(const Resident& from, std::uint32_t slot) {
    if (!from.bonds)
        return nullptr;
    const auto it = std::ranges::find(*from.bonds, slot, &Bond::slot);
    return it == from.bonds->end() ? nullptr : &*it;
}

std::vector<std::size_t> ShownBonds(const Island& island, const Resident& r) {
    std::vector<std::size_t> out;
    if (!r.bonds || !island.residents)
        return out;
    for (std::size_t k = 0; k < r.bonds->size(); ++k)
        if (std::ranges::find(*island.residents, (*r.bonds)[k].slot, &Resident::slot) != island.residents->end())
            out.push_back(k);
    return out;
}

} // namespace tlc
