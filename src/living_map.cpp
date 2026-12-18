// SPDX-License-Identifier: GPL-3.0-or-later
#include "living_map.h"

#include <algorithm>
#include <charconv>
#include <cmath>

#include "catalog.h"
#include "game_art.h"

namespace tlc::living {

std::array<float, 3> TintOf(std::optional<DayPart> part) {
    if (part == DayPart::Night)
        return {0.24f, 0.56f, 0.90f};
    if (part == DayPart::Morning)
        return {0.95f, 0.95f, 1};
    if (part == DayPart::Evening)
        return {1.05f, 0.60f, 0.38f}; // measured on the skin of one resident, one film
    return {1, 1, 1}; // the afternoon is the light of the portraits and of the clothes' own pictures
}

bool Cast::Has(std::uint32_t slot) const {
    return std::ranges::any_of(costumes, [&](const Costume& c) { return c.slot == slot; });
}
std::size_t Cast::Bytes() const {
    std::size_t sum = 0;
    for (const auto& c : costumes)
        sum += c.sheet ? c.sheet->Bytes() : 0;
    return sum;
}

std::vector<std::size_t> Choose(std::span<const Candidate> all, std::span<const std::uint32_t> before, std::size_t most) {
    const auto was = [&](const Candidate& c) { return std::ranges::find(before, c.resident->slot) != before.end(); };
    const auto can = [](const Candidate& c) { return c.resident && c.portrait && c.resident->house && c.resident->outfit; };
    std::vector<std::size_t> out;
    const auto take = [&](auto wanted) {
        for (std::size_t i = 0; i < all.size() && out.size() < most; ++i)
            if (can(all[i]) && std::ranges::find(out, i) == out.end() && wanted(all[i]))
                out.push_back(i);
    };
    take([&](const Candidate& c) { return c.out && was(c); });
    take([](const Candidate& c) { return c.out; });
    take(was);
    take([](const Candidate&) { return true; });
    std::ranges::sort(out);
    return out;
}

std::shared_ptr<const Cast> Casting::Make(std::uint64_t which_island, std::span<const Candidate> all,
                                          const Catalog& catalog, const CatalogReader& read,
                                          const AstcDecoder& astc, std::array<float, 3> tint, const std::atomic<bool>& stop) {
    drawn_ = 0;
    if (!maker_ && !failed_) {
        maker_ = FigureMaker::Load(read, astc);
        failed_ = !maker_;
    }
    if (!maker_ || stop)
        return nullptr;
    std::vector<std::uint32_t> before;
    if (last_ && last_->island == which_island)
        for (const auto& c : last_->costumes)
            before.push_back(c.slot);
    auto cast = std::make_shared<Cast>();
    cast->island = which_island;
    cast->gait = {maker_->Stride(Facing::Right, FigurePx) / MapCellPx, maker_->Stride(Facing::Down, FigurePx) / (MapCellPx * MapSquash)};
    for (const auto i : Choose(all, before)) {
        if (stop)
            return nullptr;
        const auto& who = all[i];
        Costume costume{0, who.resident->slot, who.look, nullptr};
        if (last_ && tint_ == tint)
            for (const auto& c : last_->costumes)
                if (c.look == who.look && c.slot == costume.slot)
                    costume = c;
        if (!costume.sheet) {
            auto sheet = maker_->Make(*who.resident, catalog, who.portrait, FigurePx, tint);
            ++drawn_;
            if (!sheet || sheet->width != FigureWidth || sheet->height != FigureHeight || sheet->foot != FigureFoot ||
                sheet->walk.empty() || sheet->walk.size() >= Costume::Most)
                continue; // its marker stays
            costume.id = ++id_;
            costume.sheet = std::make_shared<const FigureSheet>(std::move(*sheet));
        }
        cast->costumes.push_back(std::move(costume));
    }
    tint_ = tint;
    last_ = cast;
    return cast;
}

std::string FigureKey(std::uint32_t id, std::size_t picture) {
    return std::string(FigurePrefix) + std::to_string(id) + ":" + std::to_string(picture);
}
namespace {
std::optional<std::pair<std::uint32_t, std::size_t>> FigureOf(std::string_view name) {
    if (!name.starts_with(FigurePrefix))
        return std::nullopt;
    name.remove_prefix(FigurePrefix.size());
    std::uint32_t id = 0;
    std::size_t picture = 0;
    const auto* end = name.data() + name.size();
    const auto a = std::from_chars(name.data(), end, id);
    if (a.ec != std::errc{} || a.ptr == end || *a.ptr != ':')
        return std::nullopt;
    const auto b = std::from_chars(a.ptr + 1, end, picture);
    if (b.ec != std::errc{} || b.ptr != end)
        return std::nullopt;
    return std::pair{id, picture};
}
std::size_t PictureAt(const Costume& c, Facing facing, int step) {
    const auto count = c.sheet->walk.size();
    if (step < 0)
        return count;
    const auto* picture = &c.sheet->At(facing, step);
    const auto* first = c.sheet->walk.data();
    return picture >= first && picture < first + count ? std::size_t(picture - first) : count;
}
} // namespace

// ---- The window --------------------------------------------------------------------------------------

Window Window::Kept() const {
    Window w{std::max(zoom, 1.0), left, top};
    w.left = std::clamp(left, 0.0, Width * (1 - 1 / w.zoom));
    const double high = Height / w.zoom, last = Down(MapHeight) - high; // pan_bounds of "terrain"
    w.top = last > Down(0) ? std::clamp(top, Down(0), last) : (Height - high) / 2;
    return w;
}
std::array<double, 3> Window::Home() const {
    return {zoom, (left + Width / zoom / 2) / Width, (top + Height / zoom / 2) / Height};
}
bool Window::Near(const Window& o) const {
    return std::abs(left - o.left) * zoom < 2 && std::abs(top - o.top) * zoom < 2 && std::abs(zoom / o.zoom - 1) < 0.004;
}

// ---- The walk on the screen --------------------------------------------------------------------------

void Walk::Offer(std::shared_ptr<const Cast> cast) {
    if (on_ && cast && cast->island != on_->cast->island)
        Clear();
    coming_ = std::move(cast);
    if (!coming_)
        return;
    std::scoped_lock lock{mutex_};
    std::rotate(known_.begin(), known_.begin() + 1, known_.end());
    known_.back() = coming_;
    std::erase_if(sent_, [&](const auto& s) {
        return std::ranges::none_of(known_, [&](const auto& k) {
            return k && std::ranges::any_of(k->costumes, [&](const Costume& c) { return c.id == s.first; });
        });
    });
}

void Walk::Clear() {
    on_.reset(), next_.reset(), coming_.reset();
    now_.clear();
    track_.Clear();
}

void Walk::Turn(std::size_t from) {
    turn_ = from;
    turn_since_ = -1;
    probe_first_ = ++probe_;
}

void Walk::Ahead(std::vector<std::string>& keys, std::size_t most, std::span<const std::string> also) {
    const std::size_t part = coming_ ? most * 2 / 3 : most - 1, left = most - part - 1; // of who is on the screen; of who comes; the probe
    if (coming_) { // round after round until all are there: the host may refuse some for a moment
        std::vector<std::pair<std::uint32_t, std::uint64_t>> missing; // id, pictures not sent
        {
            std::scoped_lock lock{mutex_};
            for (const auto& c : coming_->costumes) {
                const auto it = sent_.find(c.id);
                missing.emplace_back(c.id, it == sent_.end() ? c.All() : c.All() & ~it->second);
            }
        }
        for (const auto& [id, bits] : missing)
            for (std::size_t k = 0; bits >> k != 0 && keys.size() < left; ++k)
                if (bits >> k & 1)
                    keys.push_back(FigureKey(id, k));
    }
    static const std::vector<Costume> nobody;
    const auto& costumes = on_ ? on_->cast->costumes : nobody;
    std::size_t count = also.size();
    for (const auto& c : costumes)
        count += c.Pictures();
    if (count == 0 || part == 0) {
        ready_ = true;
        return;
    }
    if (turn_since_ < 0)
        turn_since_ = clock_;
    bool next = clock_ - turn_since_ >= PartStays;
    if (!ready_) {
        std::scoped_lock lock{mutex_};
        next = probe_sent_ >= probe_first_ && clock_ - probe_at_ >= settle_;
    }
    if (next) {
        const bool last = turn_ + part >= count;
        ready_ |= last;
        Turn(last ? 0 : turn_ + part);
        turn_since_ = clock_;
    } else if (!ready_ && clock_ - turn_since_ >= ProbeAgain) {
        ++probe_;
        turn_since_ = clock_;
    }
    if (turn_ >= count || part >= count) // fewer than before, or all at once
        turn_ = 0;
    // Those who stand first: they are on the screen meanwhile. `also` last: it may change.
    std::size_t at = 0;
    const auto ask = [&](auto&& key) {
        if (at >= turn_ && at < turn_ + part)
            keys.push_back(key());
        ++at;
    };
    for (const auto& c : costumes)
        if (c.sheet)
            ask([&] { return FigureKey(c.id, c.sheet->walk.size()); });
    for (const auto& c : costumes)
        for (std::size_t k = 0; c.sheet && k < c.sheet->walk.size(); ++k)
            ask([&] { return FigureKey(c.id, k); });
    for (const auto& key : also)
        ask([&] { return key; });
    if (!ready_)
        keys.push_back(std::string(ProbePrefix) + std::to_string(probe_));
}

void Walk::Sent(std::string_view name, std::int64_t now_ms) {
    if (name.starts_with(ProbePrefix)) {
        std::uint32_t number = 0;
        std::from_chars(name.data() + ProbePrefix.size(), name.data() + name.size(), number);
        std::scoped_lock lock{mutex_};
        probe_sent_ = number, probe_at_ = now_ms;
        return;
    }
    const auto figure = FigureOf(name);
    if (!figure || figure->second >= Costume::Most)
        return;
    std::scoped_lock lock{mutex_};
    auto& sent = sent_[figure->first];
    lost_ += int(sent >> figure->second & 1);
    sent |= std::uint64_t{1} << figure->second;
    last_sent_ = now_ms;
}

const Picture* Walk::PictureOf(std::string_view name, std::shared_ptr<const Cast>& keep) const {
    static const Picture probe{1, 1, {0, 0, 0, 0}};
    if (name.starts_with(ProbePrefix))
        return &probe;
    const auto figure = FigureOf(name);
    if (!figure)
        return nullptr;
    std::scoped_lock lock{mutex_};
    for (const auto& cast : known_)
        for (std::size_t i = 0; cast && i < cast->costumes.size(); ++i) {
            const auto& c = cast->costumes[i];
            if (c.id != figure->first || figure->second >= c.Pictures())
                continue;
            keep = cast;
            return figure->second == c.sheet->walk.size() ? &c.sheet->stand : &c.sheet->walk[figure->second];
        }
    return nullptr;
}

std::vector<std::uint32_t> Walk::Out(std::uint32_t number) const {
    std::scoped_lock lock{mutex_};
    for (const auto& s : scenes_)
        if (number != 0 && s.number == number)
            return s.out;
    return {};
}

std::vector<std::uint32_t> Walk::Missing() const {
    auto out = track_.Outside(clock_);
    const auto* cast = coming_ ? coming_.get() : next_ ? next_->cast.get() : On();
    std::erase_if(out, [&](std::uint32_t slot) { return cast && cast->Has(slot); });
    return out;
}

void Walk::Step(std::int64_t now_ms, std::int64_t settle_ms) {
    clock_ = now_ms, settle_ = settle_ms;
    bool sent = coming_ != nullptr;
    if (sent) {
        std::scoped_lock lock{mutex_};
        for (const auto& c : coming_->costumes) {
            const auto it = sent_.find(c.id);
            sent &= it != sent_.end() && (it->second & c.All()) == c.All();
        }
        sent &= now_ms - last_sent_ >= settle_ms;
    }
    // Another scene: the cast whose pictures are there now, or someone went in or came out.
    const auto* last = next_ ? &*next_ : on_ ? &*on_ : nullptr;
    Scene scene{sent ? std::exchange(coming_, nullptr) : last ? last->cast : nullptr, track_.Outside(now_ms), 0};
    if (!scene.cast)
        return;
    std::erase_if(scene.out, [&](std::uint32_t slot) { return !scene.cast->Has(slot); });
    if (last && scene.cast == last->cast && scene.out == last->out)
        return;
    // The map that is there is right when the same markers are left out.
    const bool same = on_ && on_->cast->island == scene.cast->island && on_->out == scene.out;
    scene.number = same ? on_->number : last && last->cast->island == scene.cast->island && last->out == scene.out ? last->number : ++number_;
    next_ = std::move(scene);
    std::scoped_lock lock{mutex_};
    if (std::ranges::none_of(scenes_, [&](const Scene& s) { return s.number == next_->number; })) {
        std::ranges::rotate(scenes_, scenes_.begin() + 1);
        scenes_.back() = {nullptr, next_->out, next_->number};
    }
}

void Walk::MapHere(std::uint32_t number) {
    if (!next_ || next_->number != number)
        return;
    const bool dressed = !on_ || on_->cast != next_->cast;
    on_ = std::exchange(next_, std::nullopt);
    Advance(clock_);
    if (dressed)
        Turn(0);
}

void Walk::Advance(std::int64_t now_ms) {
    now_.clear();
    if (!on_)
        return;
    track_.Now(now_ms, on_->cast->gait, [&](std::uint32_t slot) {
        const auto c = std::ranges::find(on_->cast->costumes, slot, &Costume::slot);
        return c != on_->cast->costumes.end() && c->sheet && c->sheet->Back();
    }, now_);
    // Who just came out still has their marker on the map that is there.
    std::erase_if(now_, [&](const Stroller& s) { return !std::ranges::binary_search(on_->out, s.slot); });
}

const Stroller* Walk::Find(std::uint32_t slot) const {
    const auto it = std::ranges::find(now_, slot, &Stroller::slot);
    return it == now_.end() ? nullptr : &*it;
}

std::optional<std::uint32_t> Walk::At(const Window& w, double x, double y, float reach) const {
    if (!on_ || x < 0 || y < 0 || x >= Width || y >= Height)
        return std::nullopt;
    return WalkerAt(now_, float((w.left + x / w.zoom) / CellPx), float(MapRow((w.top + y / w.zoom) / Height)), float(CellPx * w.zoom),
                    FigureCells, reach, MapSquash);
}

void Walk::Figures(const Window& w, std::vector<Shown>& out) const {
    std::size_t n = 0;
    for (const auto& s : now_) {
        if (!on_)
            break;
        const auto costume = std::ranges::find(on_->cast->costumes, s.slot, &Costume::slot);
        if (costume == on_->cast->costumes.end())
            continue;
        const double x = w.X(s.x * CellPx), y = w.Y(Down(s.y)), k = w.zoom * CellPx / MapCellPx;
        if (x + FigureWidth / 2. * k <= 0 || x - FigureWidth / 2. * k >= Width || y + (FigureHeight - FigureFoot) * k <= 0 ||
            y - FigureFoot * k >= Height)
            continue;
        if (n == out.size())
            out.emplace_back();
        auto& shown = out[n++];
        shown.key = FigureKey(costume->id, PictureAt(*costume, s.facing, Ready() ? s.step : -1));
        shown.x = motion::Round(x) - FigureWidth / 2;
        shown.y = motion::Round(y) - FigureFoot;
        shown.slot = s.slot;
    }
    out.resize(n);
}

static double BubbleWide(double zoom) { return 16 + 12 * zoom; } // the bubble itself: 40 px at zoom 2, 52 at zoom 3
int Walk::BubbleScale(double zoom) {
    return motion::Round(BubbleWide(zoom) / GameArt::MarkBlob * 1000 / BubbleSide);
}
std::optional<std::pair<int, int>> Walk::BubbleAt(const Window& w, const MarkerSpot& home, int lift) {
    // On the shoulder of the marker's own balloon (ours), as on the face of the sheet.
    const double side = BubbleWide(w.zoom);
    const double x = w.X((home.x + home.width * 0.42) * CellPx) + side * 0.2;
    const double y = w.Y(Down(home.y - home.height * 0.36)) - side * (0.2 - lift / 1000.);
    if (x < -side / 2 || y < -side / 2 || x > Width + side / 2 || y > Height + side / 2)
        return std::nullopt;
    return std::pair{motion::Round(x), motion::Round(y)};
}

std::optional<std::pair<int, int>> Walk::SignAt(const Window& w, float cell_x, float top) {
    const double side = BubbleWide(w.zoom);
    const double x = w.X(cell_x * CellPx), y = w.Y(Down(top)) - side * 0.4; // their foot right over it
    if (x < -side / 2 || y < -side / 2 || x > Width + side / 2 || y > Height + side / 2)
        return std::nullopt;
    return std::pair{motion::Round(x), motion::Round(y)};
}

std::optional<HomeHit> HomeAt(const Window& w, std::span<const std::optional<MarkerSpot>> homes, const std::vector<bool>& bubbles,
                              double x, double y, double reach) {
    std::optional<HomeHit> out;
    if (!(x >= 0 && y >= 0 && x < Width && y < Height))
        return out;
    const auto touch = [&](std::size_t i, double at_x, double at_y, double wide, double high) {
        const double dx = std::abs(x - at_x), dy = std::abs(y - at_y), away = std::hypot(dx, dy);
        if (dx <= wide / 2 + reach && dy <= high / 2 + reach && (!out || away < out->away))
            out = HomeHit{i, away};
    };
    std::vector<std::pair<float, float>> over; // the homes whose bubble is another's
    for (std::size_t i = 0; i < homes.size(); ++i) {
        if (!homes[i])
            continue;
        const auto& h = *homes[i];
        touch(i, w.X(h.x * CellPx), w.Y(Down(h.y)), h.width * CellPx * w.zoom, h.height * RowPx * w.zoom);
        if (i >= bubbles.size() || !bubbles[i] || std::ranges::find(over, std::pair{h.x, h.y}) != over.end())
            continue;
        over.emplace_back(h.x, h.y);
        if (const auto at = Walk::BubbleAt(w, h, 0))
            touch(i, at->first, at->second, BubbleWide(w.zoom), BubbleWide(w.zoom));
    }
    return out;
}

// ---- The visit ---------------------------------------------------------------------------------------

void Visit::To(std::uint32_t slot, double x, double y, const Window& from, std::int64_t now) {
    if (!back_)
        back_ = way_ && !slot_ ? way_->to : from; // gliding back still: there is where the player was
    slot_ = slot;
    const auto aim = [&](double at) {
        return Window{VisitZoom, x * CellPx - at / VisitZoom, Down(y) - ArriveY / VisitZoom}.Kept();
    };
    // Near the west coast the map cannot go far enough: the resident stays on the left, the card on the right.
    auto to = aim(ArriveX);
    right_ = to.X(x * CellPx) < Width / 2 + 60;
    if (right_)
        to = aim(Width - ArriveX);
    way_ = Way{from, to, GlideThere ? now : now - motion::FrameStart(motion::Last(motion::Glide))};
    at_.reset();
    tell_ = true, dragged_ = false;
}

void Visit::Follow(double x, double y, const Window& from, std::int64_t now) {
    if (!slot_)
        return;
    const double at = right_ ? Width - ArriveX : ArriveX;
    way_ = Way{from, Window{VisitZoom, x * CellPx - at / VisitZoom, Down(y) - ArriveY / VisitZoom}.Kept(), now};
    at_.reset();
    tell_ = true, dragged_ = false;
}

void Visit::Back(const Window& from, std::int64_t now) {
    slot_.reset();
    if (!back_)
        return;
    way_ = Way{from, *back_, GlideThere ? now : now - motion::FrameStart(motion::Last(motion::Glide))};
    back_.reset();
    at_.reset();
    tell_ = true;
}

void Visit::Stay() {
    slot_.reset(), way_.reset(), back_.reset(), at_.reset();
    tell_ = false;
}

void Visit::Leave() {
    if (back_)
        at_ = back_;
    else if (way_)
        at_ = way_->to;
    tell_ = at_.has_value();
    slot_.reset(), way_.reset(), back_.reset();
}

void Visit::Hidden() {
    if (way_)
        at_ = way_->to, way_.reset();
    tell_ = at_.has_value();
}

std::optional<Window> Visit::Step(const std::optional<Window>& seen, std::int64_t now) {
    if (way_) {
        const int f = motion::FramesOf(now - way_->since);
        const double e = motion::At(motion::Glide, f) / 1000.;
        // The part of the picture that is shown grows or shrinks evenly: everything goes straight to its place.
        const auto mix = [&](double a, double b) { return a + (b - a) * e; };
        Window w{1 / mix(1 / way_->from.zoom, 1 / way_->to.zoom), mix(way_->from.left, way_->to.left), mix(way_->from.top, way_->to.top)};
        rest_ = 0;
        if (f >= motion::Last(motion::Glide)) {
            w = way_->to;
            at_ = slot_ ? std::optional{w} : std::nullopt;
            way_.reset();
            tell_ = false;
        }
        return w.Kept();
    }
    if (tell_ && at_) {
        tell_ = false, rest_ = 0;
        const auto w = *at_;
        if (!slot_)
            at_.reset();
        return w;
    }
    // Two ticks for the host to show it, and one to say so.
    if (slot_ && at_ && ++rest_ > 3 && seen && !seen->Near(*at_))
        dragged_ = true;
    return std::nullopt;
}

} // namespace tlc::living
