// SPDX-License-Identifier: GPL-3.0-or-later
#include "shop_gestures.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <tuple>

#include "canvas.h" // LinearTable
#include "profile.h" // ShownName
#include "shop_choice.h"

namespace tlc::shop {
namespace {

using pad::Key;
using pad::Verdict;

// The bubble (Balloon_Btn_00), from the captures: its colour when it is whole, the height of its body, its point below.
struct Look3 {
    std::array<int, 3> fill;
    int body;
    float scale; // of the bubble in the shop's layout (L_Balloon_00)
};
constexpr Look3 LookOf(Store s) {
    return s == Store::Food ? Look3{{254, 123, 7}, 73, 1} : s == Store::Clothes ? Look3{{27, 75, 113}, 61, 0.85f} : Look3{{73, 66, 68}, 73, 1};
}
constexpr int Tolerance = 12, FirstY = 130, LastY = 960, TextMargin = 9, TextGap = 40;

} // namespace

std::optional<Bubble> BubbleOf(const std::uint8_t* frame, Store store) {
    const auto grid = GameGridOf(store);
    if (!frame || !grid)
        return std::nullopt;
    const auto look = LookOf(store);
    const auto raw = [&](int x, int y) { return frame + (std::size_t(y) * ScreenWidth + std::size_t(x)) * 4; };
    const auto fill = [&](int x, int y) {
        const auto* p = raw(x, y);
        return std::abs(p[0] - look.fill[0]) <= Tolerance && std::abs(p[1] - look.fill[1]) <= Tolerance &&
               std::abs(p[2] - look.fill[2]) <= Tolerance;
    };
    std::optional<Bubble> out;
    int top = 0;
    for (int c = 0; c < grid->columns; ++c) {
        const int x = grid->x + grid->step * c;
        for (int y = FirstY; y < LastY; ++y) {
            // Its upper edge, then its point: only under the article it names.
            if (fill(x, y - 1) || !fill(x - 20, y + 4) || !fill(x, y + 4) || !fill(x + 20, y + 4) || !fill(x, y + 1))
                continue;
            const int under = y + look.body + 3;
            if (!fill(x, under) || !fill(x - 3, under) || !fill(x + 3, under) || fill(x - 26, under + 2) || fill(x + 26, under + 2))
                continue;
            if (out)
                return std::nullopt; // two: something else has that colour
            out = Bubble{c, y, {}};
            top = y;
            y += look.body;
        }
    }
    if (!out)
        return std::nullopt;
    // Its line: white letters over the colour, mixed in linear light. `by`: the channel that tells them best.
    const auto& lin = draw::LinearTable();
    const std::size_t by = store == Store::Food ? 2 : 0;
    const int y0 = top + TextMargin, y1 = top + look.body - TextMargin, middle = grid->x + grid->step * out->column;
    const auto ink = [&](int x, int y) {
        const float f = lin[std::size_t(look.fill[by])];
        return std::clamp((lin[raw(x, y)[by]] - f) / (1 - f), 0.f, 1.f);
    };
    const auto column = [&](int x) { // -1: not the bubble any more
        int inked = 0;
        for (int y = y0; y < y1; ++y) {
            const float a = ink(x, y);
            for (std::size_t k = 0; k < 3; ++k) {
                const float f = lin[std::size_t(look.fill[k])];
                if (std::abs(lin[raw(x, y)[k]] - (f + (1 - f) * a)) > 0.12f)
                    return -1;
            }
            inked += a > 0.4f;
        }
        return ink(x, y0) > 0.2f || ink(x, y1 - 1) > 0.2f ? -1 : inked; // its round end, then the paper: no letter is so tall
    };
    int x0 = 1 << 20, x1 = -1;
    for (const int way : {1, -1}) {
        int gap = 0;
        for (int x = middle; x >= 8 && x < ScreenWidth - 8 && gap < TextGap; x += way) {
            const int n = column(x);
            if (n < 0)
                break;
            gap = n ? 0 : gap + 1;
            if (n)
                x0 = std::min(x0, x), x1 = std::max(x1, x);
        }
    }
    if (x1 - x0 < 6)
        return std::nullopt;
    float peak = 0; // the letters of the foods are cream
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x <= x1; ++x)
            peak = std::max(peak, ink(x, y));
    if (peak < 0.6f) // it fades
        return std::nullopt;
    constexpr int Margin = 4;
    auto& m = out->label.ink;
    m.width = x1 - x0 + 1 + 2 * Margin, m.height = y1 - y0;
    m.r.resize(std::size_t(m.width) * std::size_t(m.height));
    auto hash = 0xCBF29CE484222325ull;
    for (int y = 0; y < m.height; ++y)
        for (int x = Margin; x < m.width - Margin; ++x) {
            const auto v = std::uint8_t(std::lround(255 * ink(x0 + x - Margin, y0 + y) / peak));
            m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)] = v;
            hash = (hash ^ std::uint64_t(v >> 4)) * 0x100000001B3ull;
        }
    if (look.scale != 1) { // EditNames draws them at the size of the others
        Mask big;
        big.width = int(std::lround(float(m.width) / look.scale)), big.height = int(std::lround(float(m.height) / look.scale));
        const auto at = [&](int x, int y) {
            return float(m.r[std::size_t(std::clamp(y, 0, m.height - 1)) * std::size_t(m.width) + std::size_t(std::clamp(x, 0, m.width - 1))]);
        };
        for (int y = 0; y < big.height; ++y)
            for (int x = 0; x < big.width; ++x) {
                const float u = (float(x) + .5f) * look.scale - .5f, v = (float(y) + .5f) * look.scale - .5f;
                const int a = int(std::floor(u)), b = int(std::floor(v));
                const float p = u - float(a), q = v - float(b);
                big.r.push_back(std::uint8_t(std::lround((at(a, b) * (1 - p) + at(a + 1, b) * p) * (1 - q) + (at(a, b + 1) * (1 - p) + at(a + 1, b + 1) * p) * q)));
            }
        m = std::move(big);
    }
    out->label.hash = (hash ^ std::uint64_t(m.width)) * 0x100000001B3ull;
    return out;
}

std::vector<Article> ArticlesOf(const Stock& stock, const Catalog& catalog, Store store) {
    std::vector<Article> out;
    const auto add = [&](const Good& g) {
        const auto* item = catalog.Find(g.shelf, g.hash);
        if (!item || !item->name || std::ranges::find(out, g.hash, &Article::hash) != out.end())
            return;
        if (auto name = ShownName(*item->name))
            out.push_back({g.hash, g.category, std::move(*name)});
    };
    if (store == Store::Interior) {
        for (const auto& w : WaresOf(stock, store, -1, true))
            add(w.good);
        return out;
    }
    for (const auto& g : stock.goods[std::size_t(store)])
        add(g);
    for (const auto& g : stock.offers[std::size_t(store)])
        add(g);
    return out;
}

// --- The way to it ---

const Article* Seek::Find(std::uint32_t hash) const {
    const auto at = std::ranges::find(articles, hash, &Article::hash);
    return at == articles.end() ? nullptr : &*at;
}
Verdict Seek::Give(Sought why) {
    result = why;
    return why == Sought::There ? Verdict::Done : Verdict::Stop;
}
pad::Step Seek::LookStep(const std::shared_ptr<Seek>& self) const {
    return pad::Ask([self](const pad::Picture&, pad::Driver& pad) { return self->Look(pad, self); },
                    pad::In(ScreenOf(store), Screen::Unknown), CursorLimit, CursorSettle);
}
std::vector<pad::Step> Seek::Steps(std::shared_ptr<Seek> seek) {
    const auto* to = seek ? seek->Find(seek->target) : nullptr;
    if (!to || !GameGridOf(seek->store) || !seek->places || !seek->read || seek->owner == pad::Owner::None ||
        std::ranges::count_if(seek->articles, [&](const Article& a) { return a.category == to->category && a.name == to->name; }) != 1)
        return {};
    return {seek->LookStep(seek)};
}

// The nearest place not seen yet, beside those that were: along the row first, then down.
std::optional<ShelfPlaces::Cell> Seek::Nearest(Cell from) const {
    const int columns = GameGridOf(store)->columns;
    std::optional<Cell> best;
    std::tuple<int, int, int> least;
    const int first = places->been.begin()->first, last = places->been.rbegin()->first;
    for (int row = first - 1; row <= last + 1; ++row)
        for (int c = 0; c < columns; ++c) {
            const Cell cell{row, c};
            if (places->been.contains(cell) || Nothing(cell))
                continue;
            const int dr = row - from.first, dc = c - from.second;
            const std::tuple cost{std::abs(dr) + std::abs(dc), std::abs(dr), dr < 0 || dc < 0 ? 1 : 0};
            if (!best || cost < least)
                best = cell, least = cost;
        }
    return best;
}

// The presses ended at `at`, short of where they should: what is missing there. Over a row there is always a whole one,
// or none. A press that was lost looks the same: NotThere forgets all this.
void Seek::Refused(Cell from, Cell at, Cell to) {
    if (to.first < at.first && at.first <= from.first) {
        top_ = at.first;
    } else if (to.first == from.first - 1 && at.first > from.first) { // it went round to the last row
        top_ = from.first;
    } else {
        places->none.insert(to);
        if (to.first == at.first) // nor further along that row
            for (int c = std::max(at.second + 1, 1); at.second < to.second && c < GameGridOf(store)->columns; ++c)
                places->none.insert({at.first, c});
    }
}

void Seek::Keep(Cell cell, const Article* here) {
    places->been.insert(cell);
    if (here)
        places->at[here->hash] = cell;
}

Verdict Seek::Look(pad::Driver& pad, const std::shared_ptr<Seek>& self) {
    const auto now = read();
    if (now.name == ShopReading::Name::None || now.name == ShopReading::Name::Pending)
        return Verdict::Wait; // the step's own limit counts
    const auto* here = now.name == ShopReading::Name::Known ? Find(now.hash) : nullptr;
    const auto* to = Find(target);
    if (!before_ && !here) // we must know where we are before the first press
        return Give(Sought::Lost);
    if (here && here->category != to->category)
        return Give(Sought::Elsewhere);
    if (here && here->hash == target) {
        if (before_ && now.column == aim_.second && !places->at.contains(target)) // for the next time
            places->at[target] = aim_, places->been.insert(aim_);
        return Give(Sought::There);
    }
    if (++looks_ > MostSeekLooks || (!here && ++strange_ > 8))
        return Give(Sought::Lost);

    Cell cell{before_ ? aim_.first : 0, now.column};
    if (before_ && before_->ink == now.ink && before_->column == now.column) { // it did not move
        if (++same_ < 2)
            return Verdict::Wait; // or not yet
        cell = before_->cell;
        Refused(cell, cell, aim_);
    } else if (here) {
        const auto known = places->at.find(here->hash);
        if (known != places->at.end() && known->second.second != now.column) { // the shelf was sorted again
            places->Forget();
            top_ = INT32_MIN;
        } else if (known != places->at.end()) {
            cell = known->second;
            if (before_ && cell != aim_) // it went round, or a row is shorter than the others
                Refused(before_->cell, cell, aim_);
        } else if (!before_) { // an unknown place among known ones
            places->Forget();
        } else if (cell != aim_) {
            Refused(before_->cell, cell, aim_);
        }
    }
    same_ = 0;
    Keep(cell, here);

    std::optional<Cell> next;
    if (const auto known = places->at.find(target); known != places->at.end()) {
        if (known->second != cell && ++direct_ <= 3)
            next = known->second;
        else
            places->Forget(), top_ = INT32_MIN, Keep(cell, here);
    }
    if (!next)
        next = Nearest(cell);
    if (!next) {
        places->none.clear();
        return Give(Sought::NotThere);
    }

    std::vector<pad::Step> steps;
    const auto press = [&](int by, Key less, Key more) {
        for (int i = 0; i < std::abs(by) && steps.size() < std::size_t(MostSeekBurst); ++i)
            steps.push_back(pad::Tap(by < 0 ? less : more, pad::In(ScreenOf(store))));
    };
    const int down = next->first - cell.first, along = next->second - cell.second;
    press(down, Key::Up, Key::Down);
    const int rows = int(steps.size());
    press(along, Key::Left, Key::Right);
    const int rest = int(steps.size()) - rows;
    before_ = Before{cell, now.ink, now.column};
    aim_ = {cell.first + (down < 0 ? -rows : rows), cell.second + (along < 0 ? -rest : rest)};
    steps.push_back(LookStep(self));
    return pad.Then(owner, std::move(steps)) ? Verdict::Next : Give(Sought::Lost);
}

} // namespace tlc::shop
