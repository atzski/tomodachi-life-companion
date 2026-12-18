// SPDX-License-Identifier: GPL-3.0-or-later
#include "studio_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "canvas.h"
#include "profile.h"
#include "zstd_decode.h"

namespace tlc {
namespace {

using namespace draw;
using namespace studio;
using motion::At;
using motion::FramesOf;
using motion::Last;

constexpr const char* Head = "module:tlc:studio:";

// UGCEditor_UGCListAll_00 ListSwitchIn / ListSwitchOut (N_ListGrp_00): the list, and what comes and goes over
// the canvas (ours: whether the game fades its grids is not known).
constexpr auto ListIn = motion::Table<6>({{0, 0, 0}, {6, 255, 0}});
constexpr auto ListOut = motion::Table<4>({{0, 255, 0}, {4, 0, 0}});
constexpr motion::Pace ListPace{ListIn, ListOut};
constexpr std::size_t FirstTiles = 15; // on screen before any scroll: 5 a row
// UGCEditor_AtelierMenu_00 InContent / OutContent (N_ContentGrp_00): from a sheet to the other.
constexpr auto ContentIn = motion::Table<10>({{0, 0, 0}, {10, 255, 0}});
constexpr auto ContentOut = motion::Table<8>({{0, 255, -31.875}, {8, 0, 0}});
constexpr motion::Pace ContentPace{ContentIn, ContentOut};
// Button_UEColor_01 Decide (N_All_00, the x scale) from Select's 1.0508, which a chosen colour keeps: ours, the
// game goes back to 1 and shows its choice with a tick.
constexpr auto BlobPress = motion::Table<8>({{0, 1.0508, 0}, {2, .95, 0}, {8, 1.0508, 0}}, 1000);
constexpr int BlobChosenScale = BlobPress.back();
constexpr int SlideWidth = 120; // the way of the card's contents, as on the page of things

// Colours of the panes of UGCEditor_DrawSpace_00 and Button_UEColor_01, raw; their opacities multiplied.
constexpr Colour FrameBand = Raw(255, 193, 72, 127);                                                          // P_Frame
constexpr Colour GridLarge = Raw(217, 110, 0, 120), GridMiddle = Raw(74, 74, 74, 157), GridSmall = Raw(91, 65, 31, 100);
constexpr Colour CutOff = Raw(28, 28, 28), Folds = Raw(0, 253, 253, 160); // P_ObjectMask_00, P_ObjectMaskGuide_00
constexpr Colour BlobRim = White, BlobEdge = Raw(200, 200, 200), RimChosen = Raw(255, 197, 22), EdgeChosen = Raw(206, 155, 13);
constexpr Colour ButtonPaper = Raw(255, 228, 155), ButtonChosen = Raw(255, 55, 0); // Button_CategoryIcon_00
constexpr Colour EmptyInk = Raw(255, 179, 48);                                    // UGCEditor_UGCListAll_00, P_Base_00
constexpr std::uint8_t CheckLight = 0xE6, CheckDark = 0xCB; // UGCEditor_TransparentBg00^o, measured on its texels

std::string Key(const char* kind, std::uint32_t look) {
    char out[64];
    std::snprintf(out, sizeof out, "%s%s:%08x", Head, kind, unsigned(look));
    return out;
}
// With the name the player gave it.
std::string TileKey(const PageTick& t, const Creation& made) {
    return Key("tile", made.look) + ":" + std::to_string(int(t.lang));
}
std::string Numbered(const char* kind, int a, int b) {
    return std::string(Head) + kind + ":" + std::to_string(a) + ":" + std::to_string(b);
}
std::string Hex(const DrawnColour& c) {
    char out[8];
    std::snprintf(out, sizeof out, "%02x%02x%02x", c.r, c.g, c.b);
    return out;
}

// The icon of a kind, ink on nothing: the tabs of the game's list, and for the two it leaves out, the icon
// of the furniture of houses (Menu_Item_00) and the face of the colour sheet.
std::optional<Mask> KindIcon(const RomReader& rom, CreationKind kind) {
    static constexpr std::array<std::pair<const char*, const char*>, CreationKindCount> Icons{
        {{"UGCEditor_UGCListAll_00", "IconCatClothes^s"},
         {"UGCEditor_UGCListAll_00", "IconCatFood^s"},
         {"UGCEditor_UGCListAll_00", "IconCatOther^s"},
         {"UGCEditor_UGCListAll_00", "IconCatExterior^s"},
         {"UGCEditor_UGCListAll_00", "IconCatOBJNomal^s"},
         {"UGCEditor_UGCListAll_00", "IconCatGround^s"},
         {"Menu_Item_00", "IconInteriorSet^s"},
         {"UGCEditor_DlgColor_00", "IconCatFaceS^s"}}};
    const auto [layout, name] = Icons[std::size_t(kind)];
    auto masks = LayoutMasks(rom, layout, {name});
    return masks ? std::optional{std::move((*masks)[0])} : std::nullopt;
}

void Stamp(GameArt::Canvas& c, const Mask& m, float x, float y, float w, float h, const Colour& colour) {
    c.Paint(x, y, w, h, [&](float a, float b, Colour& out) {
        out = colour;
        return m.At((a - x) / w * float(m.width), (b - y) / h * float(m.height));
    });
}

// A picture brought to w x h: averaged when it shrinks, its own pixels when it grows (what the player drew).
Picture Fit(const Picture& p, int w, int h) {
    if (int(p.width) >= w && int(p.height) >= h)
        if (auto small = Downscale({int(p.width), int(p.height), true, p.rgba}, w, h))
            return {std::uint32_t(w), std::uint32_t(h), std::move(small->pixels)};
    Picture out{std::uint32_t(w), std::uint32_t(h), ByteVector(std::size_t(w) * std::size_t(h) * 4)};
    for (std::size_t y = 0; y < out.height; ++y)
        for (std::size_t x = 0; x < out.width; ++x)
            std::copy_n(p.rgba.data() + (y * p.height / out.height * p.width + x * p.width / out.width) * 4, 4,
                        out.rgba.data() + (y * out.width + x) * 4);
    return out;
}

// The drawing on a white sheet with the game's corners, or the icon of its kind when its files say nothing.
void Sheet(GameArt::Canvas& c, const PageDraw& d, const Creation& made, int x, int y, int side, int inset) {
    const auto& corner = c.art.MiddleCorner();
    c.Box(corner, float(x) + 1, float(y) + 4, float(side), float(side), Shadow);
    c.Box(corner, float(x), float(y), float(side), float(side), White);
    const int in = side - 2 * inset;
    if (const auto p = CreationThumb(made)) {
        c.Lay(Fit(*p, in, in), x + inset, y + inset);
    } else if (const auto icon = KindIcon(d.Rom(), made.kind)) {
        const float s = float(in) * 0.6f, at = (float(side) - s) / 2;
        Stamp(c, *icon, float(x) + at, float(y) + at, s, s, BlobEdge);
    }
}

// The player's own word, with the capital every name has on the companion; as it is when it cannot have one.
std::string NameOf(const Creation& made) {
    return ShownName(made.name).value_or(made.name);
}

// A drop of the game's round buttons, w x h, with something on it.
template <class F>
Picture Drop(const GameArt& art, int w, int h, bool chosen, F put) {
    GameArt::Canvas c{art, w, h};
    const float s = float(std::min(w, h)) * 0.96f;
    Stamp(c, art.DropBase(), (float(w) - s) / 2, (float(h) - s) / 2, s, s, chosen ? ButtonChosen : ButtonPaper);
    put(c);
    return c.Finish();
}

} // namespace

// ---- The save ------------------------------------------------------------------------------------
void StudioPage::Save(const PageSave& save) {
    auto next = std::make_shared<Shelf>();
    next->list = save.island.creations;
    next->entered = save.player.UInt("Unlock.EnterAtelierCount").value_or(0) != 0;
    if (next->list && !next->list->all.empty()) {
        next->tabs.push_back(-1);
        for (int k = 0; k < int(CreationKindCount); ++k)
            if (std::ranges::any_of(next->list->all, [&](const Creation& c) { return int(c.kind) == k; }))
                next->tabs.push_back(k);
    }
    std::scoped_lock lock{mutex_};
    shelf_ = std::move(next);
}

std::shared_ptr<const StudioPage::Shelf> StudioPage::Current() const {
    std::scoped_lock lock{mutex_};
    return shelf_;
}
const Creation* StudioPage::Of(const Shelf& s, std::uint32_t look) {
    if (!s.list || look == 0)
        return nullptr;
    const auto at = std::ranges::find(s.list->all, look, &Creation::look);
    return at == s.list->all.end() ? nullptr : &*at;
}

// ---- The tick ------------------------------------------------------------------------------------
void StudioPage::Filter(const Shelf& s) {
    tiles_.clear();
    if (s.list)
        for (const auto& c : s.list->all)
            if ((tab_ < 0 || int(c.kind) == tab_) && tiles_.size() < std::size_t(MaxTiles))
                tiles_.push_back(&c);
}
std::size_t StudioPage::IndexOf(std::uint32_t look) const {
    const auto at = std::ranges::find(tiles_, look, [](const Creation* c) { return c->look; });
    return at == tiles_.end() ? SIZE_MAX : std::size_t(at - tiles_.begin());
}
// The faces are part of the card: another key once one more has been seen.
std::string StudioPage::CardKey(const PageTick& t, const Creation& c) {
    std::uint64_t h = 14695981039346656037ull;
    for (const auto slot : c.residents)
        h = (h ^ t.FaceKey(slot) ^ slot) * 1099511628211ull;
    char out[24];
    std::snprintf(out, sizeof out, ":%08x", unsigned(h ^ h >> 32));
    return Key("card", c.look) + out + t.Tag();
}

bool StudioPage::Loaded(const PageTick& t) const {
    return t.generation == 0 || (shown_of_ && std::ranges::all_of(opening_, [&](const auto& key) { return t.Here(key); }));
}

void StudioPage::Publish(PageTick& t) {
    opening_.clear();
    const auto shelf = Current();
    const bool ready = t.art && shelf;
    t.I64("studio.ready", ready);
    if (!ready)
        return;
    if (shelf != shown_of_) {
        shown_of_ = shelf;
        if (std::ranges::find(shelf->tabs, tab_next_) == shelf->tabs.end())
            tab_next_ = -1; // the last of its kind was thrown away
        tab_ = tab_next_;
        Filter(*shelf);
    }
    if (!t.shown) { // left with a card open: the page comes back without it. The model stays.
        card_ = {}, card_want_ = model_want_ = 0, slide_.reset();
        if (!model_.Live())
            model_ = {}, gallery_ = {motion::Card::Open};
    }
    for (auto* c : {&gallery_, &model_})
        c->Step(t.now, ContentPace);
    PublishModel(t, *shelf);
    PublishCard(t, *shelf);
    PublishGallery(t, *shelf);
    t.Moving(gallery_.Moving() || model_.Moving() || card_.Moving());
}

void StudioPage::PublishGallery(PageTick& t, const Shelf& s) {
    // One after the other, as the game's menus: each sheet comes once the other is gone.
    if (!model_.Drawn() && model_want_ == 0)
        gallery_.Enter(t.now, ContentPace);
    const bool drawn = gallery_.Drawn();
    const int fx = gallery_.Value(t.now, ContentPace);
    t.I64("studio.gallery", drawn);
    t.I64("studio.gallery_live", gallery_.Live() && !card_.Drawn());
    t.Alpha("studio.gallery_fx", fx);

    // The list: it fades out, changes, fades in (ListSwitch).
    int list = 255;
    if (tab_next_ != tab_) {
        const int f = FramesOf(t.now - tiles_out_);
        list = At(ListOut, f);
        t.Moving();
        if (f >= Last(ListOut)) {
            tab_ = tab_next_;
            tiles_in_ = t.now;
            Filter(s);
        }
    } else if (tiles_in_ != 0) {
        const int f = FramesOf(t.now - tiles_in_);
        list = At(ListIn, f);
        if (f >= Last(ListIn))
            tiles_in_ = 0;
        else
            t.Moving();
    }
    t.Alpha("studio.list_fx", list * fx / 255);
    t.I64("studio.tab", tab_ + 1);
    t.I64("studio.count", drawn ? std::int64_t(tiles_.size()) : 0);
    char name[32];
    for (std::size_t i = 0; drawn && i < tiles_.size(); ++i) {
        std::snprintf(name, sizeof name, "studio.t%zu", i);
        t.Text(name, TileKey(t, *tiles_[i]));
        if (i < FirstTiles)
            opening_.push_back(TileKey(t, *tiles_[i]));
    }
    const auto tabs = std::int64_t(s.tabs.size());
    t.I64("studio.tabs", drawn ? tabs : 0);
    t.I64("studio.tabs_x", (1240 - (tabs * TabPitch - (TabPitch - TabSide))) / 2);
    for (std::size_t i = 0; i < s.tabs.size(); ++i) {
        const bool to = s.tabs[i] == tab_next_;
        const int f = FramesOf(t.now - press_at_);
        const bool pressed = to && press_at_ != 0 && f < Last(motion::ShelfPress);
        t.Moving(pressed);
        std::snprintf(name, sizeof name, "studio.tab%zu", i);
        opening_.push_back(Numbered("tab", s.tabs[i], to && (!pressed || f >= motion::ShelfLights)));
        t.Text(name, opening_.back());
        std::snprintf(name, sizeof name, "studio.tab%zu_s", i);
        t.I64(name, pressed ? At(motion::ShelfPress, f) : 1000);
    }
    t.I64("studio.empty", tabs == 0 && drawn);
    // The workshop's own pictures only once the player has been there.
    t.Text("studio.empty_src", std::string(Head) + (!s.list ? "empty:2:" : s.entered ? "empty:1:" : "empty:0:") + std::to_string(int(t.lang)));
}

void StudioPage::PublishCard(PageTick& t, const Shelf& s) {
    card_.Step(t.now, motion::CardAlpha);
    if (!card_.Drawn())
        card_of_ = 0, slide_.reset();
    if ((card_of_ != 0 && !Of(s, card_of_)) || (slide_ && !Of(s, slide_->to)))
        card_ = {}, card_of_ = card_want_ = 0, slide_.reset(); // drawn again, or thrown away in the game
    // Opened once its picture is there, not on an empty frame.
    if (const auto* want = card_want_ != card_of_ ? Of(s, card_want_) : nullptr) {
        const auto key = CardKey(t, *want);
        t.Text("studio.card_want", key);
        t.Moving();
        if (t.Here(key) && !card_.Drawn()) {
            card_of_ = card_want_;
            card_.Enter(t.now, motion::CardAlpha);
        }
    }
    int body = 255, dx = 0;
    if (slide_) {
        const int out = FramesOf(t.now - slide_->out_at);
        if (slide_->in_at == 0 && out >= Last(motion::SlideOut) && t.Here(CardKey(t, *Of(s, slide_->to)))) {
            slide_->in_at = t.now;
            card_of_ = slide_->to;
        }
        const bool in = slide_->in_at != 0;
        const int f = in ? FramesOf(t.now - slide_->in_at) : out;
        body = in ? At(motion::SlideIn, f) : At(motion::SlideOut, f);
        dx = slide_->way * (in ? At(motion::SlideInX, f) : At(motion::SlideOutX, f)) * SlideWidth / 100;
        t.Moving();
        if (in && f >= Last(motion::SlideIn))
            slide_.reset();
    }
    const auto* c = Of(s, card_of_);
    const bool drawn = card_.Drawn() && c, live = card_.Live() && c;
    const int fx = card_.Value(t.now, motion::CardAlpha);
    t.I64("studio.has_card", drawn);
    t.I64("studio.card_live", live);
    t.Alpha("studio.veil", card_.Value(t.now, motion::Veil));
    t.Alpha("studio.card_fx", fx);
    t.Alpha("studio.body_fx", fx * body / 255);
    t.I64("studio.card_s", card_.Value(t.now, motion::CardScale));
    t.I64("studio.card_dx", dx);
    const bool somewhere = c && !c->cells.empty(), file = c && (c->canvas || c->texture || c->thumb);
    t.I64("studio.can_locate", drawn && somewhere);
    t.I64("studio.locate_live", live && !slide_ && somewhere);
    t.I64("studio.can_model", drawn && file);
    t.I64("studio.model_live", live && !slide_ && file);
    if (!drawn)
        return;
    t.Text("studio.card", CardKey(t, *c));
    const auto i = IndexOf(slide_ ? slide_->to : card_of_);
    const bool left = i != SIZE_MAX && i > 0, right = i != SIZE_MAX && i + 1 < tiles_.size();
    t.Alpha("studio.left_fx", left ? fx : 0);
    t.Alpha("studio.right_fx", right ? fx : 0);
    if (left)
        t.Text("studio.card_prev", CardKey(t, *tiles_[i - 1]));
    if (right)
        t.Text("studio.card_next", CardKey(t, *tiles_[i + 1]));
}

void StudioPage::PublishModel(PageTick& t, const Shelf& s) {
    // It replaces the gallery once its drawing is there, and the gallery gone.
    if (const auto* want = Of(s, model_want_)) {
        const auto key = Key("canvas", want->look) + t.Tag();
        t.Text("studio.canvas_want", key);
        t.Moving();
        if (t.Here(key)) {
            card_want_ = 0;
            card_.Leave(t.now, motion::CardAlpha);
            gallery_.Leave(t.now, ContentPace);
            if (!gallery_.Drawn() && card_.state != motion::Card::Out) {
                model_of_ = std::exchange(model_want_, 0);
                colour_ = 0, glide_at_ = blob_at_ = 0;
                model_.Enter(t.now, ContentPace);
            }
        }
    } else {
        model_want_ = 0;
    }
    const auto* c = Of(s, model_of_);
    if (!model_.Drawn() || !c) // drawn again in the game: back to the gallery, which has the new one
        model_ = {}, model_of_ = 0, c = nullptr;
    const int fx = model_.Value(t.now, ContentPace);
    t.I64("studio.model", model_.Drawn());
    t.I64("studio.model_on", model_.Live());
    t.Alpha("studio.model_fx", fx);
    if (!c)
        return;
    Model m;
    {
        std::scoped_lock lock{mutex_};
        if (const auto at = models_.find(c->look); at != models_.end())
            m = at->second;
    }
    t.Text("studio.canvas", Key("canvas", c->look) + t.Tag());
    char name[32];
    for (std::size_t i = 0; i < grids_.size(); ++i) { // halves; and quarters; and sixteenths
        auto& g = grids_[i];
        int(i) < grid_ ? g.Enter(t.now, ListPace) : g.Leave(t.now, ListPace);
        g.Step(t.now, ListPace);
        t.Moving(g.Moving());
        std::snprintf(name, sizeof name, "studio.grid%zu_fx", i);
        t.Alpha(name, g.Value(t.now, ListPace) * fx / 255);
    }
    for (int i = 0; i < Grids; ++i) {
        std::snprintf(name, sizeof name, "studio.gb%d", i);
        t.Text(name, Numbered("grid", i, i == grid_));
    }
    folds_ ? folds_card_.Enter(t.now, ListPace) : folds_card_.Leave(t.now, ListPace);
    folds_card_.Step(t.now, ListPace);
    t.Moving(m.guide && folds_card_.Moving());
    t.I64("studio.has_folds", m.guide);
    t.I64("studio.folds_live", m.guide && model_.Live());
    if (m.guide) {
        t.Alpha("studio.folds_fx", folds_card_.Value(t.now, ListPace) * fx / 255);
        t.Text("studio.folds", Key("guide", c->look));
        t.Text("studio.folds_button", Numbered("folds", 0, folds_));
    }

    const auto n = std::min(m.colours.size(), Blobs);
    t.I64("studio.colours", std::int64_t(n));
    t.I64("studio.has_colours", n > 0);
    if (n == 0)
        return;
    colour_ = std::min(colour_, n - 1);
    for (std::size_t i = 0; i < n; ++i) {
        const int f = FramesOf(t.now - blob_at_);
        const bool pressed = i == colour_ && blob_at_ != 0 && f < Last(BlobPress);
        t.Moving(pressed);
        std::snprintf(name, sizeof name, "studio.c%zu", i);
        t.Text(name, std::string(Head) + "blob:" + Hex(m.colours[i]) + ":" + (i == colour_ ? "1" : "0"));
        std::snprintf(name, sizeof name, "studio.c%zu_s", i);
        t.I64(name, pressed ? At(BlobPress, f) : i == colour_ ? BlobChosenScale : 1000);
    }
    const auto to = PlaceInPicker(m.colours[colour_]);
    auto at = to;
    if (glide_at_ != 0) { // the cursors go to the colour with the curve of SizeChange: ours
        const int f = FramesOf(t.now - glide_at_);
        const float k = float(At(motion::Glide, f)) / 1000;
        at = {glide_from_.x + (to.x - glide_from_.x) * k, glide_from_.y + (to.y - glide_from_.y) * k,
              glide_from_.hue + (to.hue - glide_from_.hue) * k};
        t.Moving(f < Last(motion::Glide));
    }
    t.Text("studio.field", std::string(Head) + "field:" + std::to_string(std::lround(to.hue * 360)));
    t.I64("studio.pick_x", std::lround(at.x * float(PickerWidth - 1)));
    t.I64("studio.pick_y", std::lround(at.y * float(PickerHeight - 1)));
    t.I64("studio.hue_x", std::lround(at.hue * float(HueWidth - 1)));
}

bool StudioPage::Act(PageTick& t, std::string_view action, std::int64_t argument) {
    const auto shelf = shown_of_;
    if (!shelf)
        return false;
    const auto n = argument < 0 ? SIZE_MAX : std::size_t(argument);
    const auto tile = [&](std::size_t i) { return i < tiles_.size() ? tiles_[i]->look : 0u; };
    const auto step = [&](int way) {
        const auto i = IndexOf(card_of_);
        if (!card_.Live() || slide_ || model_want_ != 0 || i == SIZE_MAX || (way < 0 && i == 0) || tile(i + std::size_t(way)) == 0)
            return false;
        slide_ = Slide{way, tile(i + std::size_t(way)), t.now, 0};
        card_want_ = slide_->to;
        cell_next_ = 0;
        return true;
    };
    const auto* c = Of(*shelf, card_of_);
    if (action == "studio_tab") {
        if (!gallery_.Live() || card_.Drawn() || n >= shelf->tabs.size() || tab_next_ != tab_ || shelf->tabs[n] == tab_)
            return false;
        tab_next_ = shelf->tabs[n];
        tiles_out_ = press_at_ = t.now;
        return true;
    }
    if (action == "studio_open") {
        if (!gallery_.Live() || card_.Drawn() || tab_next_ != tab_ || tile(n) == 0)
            return false;
        card_want_ = tile(n);
        cell_next_ = 0;
        return true;
    }
    if (action == "studio_close") {
        if (!card_.Live() || model_want_ != 0)
            return false;
        card_want_ = 0;
        card_.Leave(t.now, motion::CardAlpha);
        return true;
    }
    if (action == "studio_prev")
        return step(-1);
    if (action == "studio_next")
        return step(1);
    if (action == "studio_locate") {
        if (!c || c->cells.empty() || !card_.Live() || slide_)
            return false;
        t.Locate(c->cells[cell_next_++ % c->cells.size()]); // each tap, the next place
        return true;
    }
    if (action == "studio_model") {
        if (!c || !card_.Live() || slide_)
            return false;
        model_want_ = card_of_;
        return true;
    }
    if (!model_.Live())
        return false;
    if (action == "studio_gallery") {
        model_.Leave(t.now, ContentPace);
        return true;
    }
    if (action == "studio_grid") {
        if (n >= std::size_t(Grids))
            return false;
        if (grid_ == int(argument))
            t.Same();
        grid_ = int(argument);
        return true;
    }
    if (action == "studio_folds") {
        folds_ = !folds_;
        return true;
    }
    if (action == "studio_colour") {
        std::scoped_lock lock{mutex_};
        const auto m = models_.find(model_of_);
        if (m == models_.end() || n >= m->second.colours.size())
            return false;
        if (n != colour_)
            glide_from_ = PlaceInPicker(m->second.colours[std::min(colour_, m->second.colours.size() - 1)]), glide_at_ = t.now;
        else
            t.Same();
        blob_at_ = t.now;
        colour_ = n;
        return true;
    }
    return false;
}

// ---- The pictures --------------------------------------------------------------------------------
Picture StudioPage::DrawTile(const PageDraw& d, const Creation& made) {
    GameArt::Canvas c{d.Art(), TileWidth, TileHeight};
    constexpr int Side = 188;
    Sheet(c, d, made, (TileWidth - Side) / 2, 4, Side, 10);
    const auto lines = c.Lines(NameOf(made), 0.42f, TileWidth - 16, 1);
    if (!lines.empty())
        c.Text(TileWidth / 2.f, 216, lines[0], {0.42f, Ink}, 1, TileWidth - 16);
    return c.Finish();
}

Picture StudioPage::DrawCard(const PageDraw& d, const Creation& made) {
    // Over GameArt::CardFrame: the window at (56, 110), 340 a side; the name over the line at y = 196.
    GameArt::Canvas c{d.Art(), ItemCardWidth, ItemCardHeight};
    Sheet(c, d, made, 76, 130, 300, 14);
    constexpr float X = 424, Wide = 666, IconSide = 58;
    if (const auto icon = KindIcon(d.Rom(), made.kind))
        Stamp(c, *icon, X, 150 - IconSide / 2 - 2, IconSide, IconSide, Ink);
    if (!made.name.empty())
        c.Text(X + IconSide + 14, 150, NameOf(made), {0.8f, Ink}, 0, Wide - IconSide - 14);
    // The faces of those who wear it, own it or live in it: ours, as the card of a thing.
    constexpr int Diameter = 88, Pitch = 110, Row = 6, Most = 12, Top = 276, Between = 106;
    const int all = int(made.residents.size()), shown = all > Most ? Most - 1 : all;
    for (int i = 0; i < shown; ++i) {
        const auto face = d.Art().FacePicture(d.Face(made.residents[std::size_t(i)]), GameArt::RingWhite, Diameter);
        const int x = int(X) + Diameter / 2 + i % Row * Pitch, y = Top + i / Row * Between;
        c.Lay(face, x - int(face.width) / 2, y - int(face.height) / 2);
    }
    if (all > shown)
        c.Text(X + Diameter / 2.f + float((Row - 1) * Pitch), float(Top + Between), "+" + std::to_string(all - shown), {0.6f, Ink}, 1, Diameter);
    return c.Finish();
}

Picture StudioPage::DrawCanvas(const PageDraw& d, const Creation& made) {
    // P_Transparent: the squares of UGCEditor_TransparentBg00^o, 32 texels repeated; the drawing over them.
    Picture out{std::uint32_t(CanvasSide), std::uint32_t(CanvasSide), ByteVector(std::size_t(CanvasSide) * CanvasSide * 4, 255)};
    for (std::size_t i = 0; i < out.rgba.size() / 4; ++i) {
        const bool light = (i % CanvasSide / 16 + i / CanvasSide / 16) % 2 == 0;
        std::fill_n(out.rgba.data() + i * 4, 3, light ? CheckLight : CheckDark);
    }
    Model m;
    if (const auto p = CreationDrawing(made)) {
        m.colours = ColoursOf(*p, Blobs);
        const auto big = Fit(*p, CanvasSide, CanvasSide);
        const auto& linear = LinearTable();
        const auto& encode = SrgbTable();
        for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
            const float a = float(big.rgba[i + 3]) / 255;
            for (std::size_t k = 0; a > 0 && k < 3; ++k)
                out.rgba[i + k] = encode[std::size_t((linear[big.rgba[i + k]] * a + linear[out.rgba[i + k]] * (1 - a)) * 4096 + 0.5f)];
        }
    }
    const auto guide = GuideOf(d.Rom(), made);
    m.guide = !guide.mask.empty() || !guide.folds.empty();
    std::scoped_lock lock{mutex_};
    if (models_.size() > 2 * std::size_t(MaxTiles))
        models_.clear();
    models_[made.look] = std::move(m);
    return out;
}

// P_ObjectMask_00 and P_ObjectMaskGuide_00: what will not be seen on the thing, and where it folds.
Picture StudioPage::DrawGuide(const PageDraw& d, const Creation& made) {
    GameArt::Canvas c{d.Art(), CanvasSide, CanvasSide};
    const auto guide = GuideOf(d.Rom(), made);
    const auto packed = d.Rom()("Tex/Pack/UgcEditorMask.bntx.zs");
    const auto pack = packed ? ZstdDecode(*packed, 64u << 20) : std::nullopt;
    for (const auto& [name, colour] : {std::pair{&guide.mask, CutOff}, std::pair{&guide.folds, Folds}})
        if (const auto mask = !pack || name->empty() ? std::nullopt : BntxImage(*pack, *name, d.Astc())) {
            const auto big = Fit({std::uint32_t(mask->width), std::uint32_t(mask->height), mask->pixels}, CanvasSide, CanvasSide);
            for (std::size_t i = 0; i < big.rgba.size() / 4; ++i)
                c.Put(int(i % CanvasSide), int(i / CanvasSide), colour, float(big.rgba[i * 4 + 3]) / 255);
        }
    return c.Finish();
}

std::optional<Picture> StudioPage::Draw(const PageDraw& d, const std::string& rest) {
    const auto& art = d.Art();
    if (rest == "paper")
        return art.MapFrame();
    if (rest == "sheet") // the paper of the things' page without its title: the creations' own (ours)
        return art.ItemsPaper(ItemsShelf::Creations, "", "");
    if (!art.HasItems())
        return std::nullopt;
    const auto colon = rest.find(':');
    const auto kind = rest.substr(0, colon), tail = colon == rest.npos ? std::string{} : rest.substr(colon + 1);
    const auto next = tail.find(':');
    const bool chosen = next != tail.npos && tail.substr(next + 1) == "1";
    const int number = std::atoi(tail.c_str());

    if (kind == "tile" || kind == "card" || kind == "canvas" || kind == "guide") {
        const auto shelf = Current();
        const auto* made = shelf ? Of(*shelf, std::uint32_t(std::strtoul(tail.c_str(), nullptr, 16))) : nullptr;
        if (!made)
            return std::nullopt;
        return kind == "tile" ? DrawTile(d, *made) : kind == "card" ? DrawCard(d, *made) : kind == "canvas" ? DrawCanvas(d, *made) : DrawGuide(d, *made);
    }
    if (kind == "tab") {
        if (number < 0)
            return art.ShelfIcon(std::size_t(ItemsShelf::Creations), chosen);
        const auto icon = number < int(CreationKindCount) ? KindIcon(d.Rom(), CreationKind(number)) : std::nullopt;
        return icon ? std::optional{art.RoundButton(*icon, chosen)} : std::nullopt;
    }
    if (kind == "empty") {
        GameArt::Canvas c{art, ItemsPaperWidth, 520};
        constexpr float Middle = ItemsPaperWidth / 2.f;
        float y = 330;
        if (number == 1) { // where the player has been: the workshop's own picture
            if (const auto p = LayoutPictures(d.Rom(), "UGCEditor_Category_06", {"UGCEditor_IconCategoryAtelierMake_00^w"}, d.Astc()))
                c.Lay((*p)[0], int(Middle) - int((*p)[0].width) / 2, 60);
            y = 390;
        } else if (const auto brush = LayoutMasks(d.Rom(), "Menu_Item_00", {"IconCatUGC^s"})) {
            Stamp(c, (*brush)[0], Middle - 84, 100, 168, 168, EmptyInk);
        }
        c.Text(Middle, y, number == 2 ? Say(d.Language(), Word::CreationsUnreadable) : Say(d.Language(), Word::NoCreation), {0.6f, Ink}, 1, 900);
        return c.Finish();
    }
    if (kind == "frame") { // P_Frame: 20 px around the canvas, WdCorner24_00
        GameArt::Canvas c{art, FrameSide, FrameSide};
        c.Box(art.SmallCorner(), 0, 0, FrameSide, FrameSide, FrameBand);
        return c.Finish();
    }
    if (kind == "lines") { // N_GridL_00, N_GridM_00, N_GridS_00, centred on their lines
        GameArt::Canvas c{art, CanvasSide, CanvasSide};
        const int parts = number == 0 ? 2 : number == 1 ? 4 : 16;
        const float wide = number == 0 ? 6.f : number == 1 ? 4.f : 2.f;
        const Colour colour = number == 0 ? GridLarge : number == 1 ? GridMiddle : GridSmall;
        const auto line = [&](float, float, Colour& out) { return out = colour, 1.f; };
        for (int i = 1; i < parts; ++i) {
            if ((number == 1 && i == 2) || (number == 2 && i % 4 == 0))
                continue; // drawn by a larger grid
            const float at = float(i * CanvasSide / parts) - wide / 2;
            c.Paint(at, 0, wide, float(CanvasSide), line);
            c.Paint(0, at, float(CanvasSide), wide, line);
        }
        return c.Finish();
    }
    if (kind == "grid") { // UGCEditor_DrawMenu_00: no grid (IconGrid03), halves, quarters, sixteenths
        static constexpr std::array Names{"UGCEditor_IconGrid03^w", "UGCEditor_IconGrid00^w", "UGCEditor_IconGrid01^w",
                                          "UGCEditor_IconGrid02^w"};
        const auto icon = number >= 0 && number < Grids
                              ? LayoutPictures(d.Rom(), "UGCEditor_DrawMenu_00", {Names[std::size_t(number)]}, d.Astc(), 56)
                              : std::nullopt;
        if (!icon)
            return std::nullopt;
        return Drop(art, GridButtonWidth, GridButtonHeight, chosen, [&](GameArt::Canvas& c) {
            const auto& p = (*icon)[0];
            c.Lay(p, (GridButtonWidth - int(p.width)) / 2, (GridButtonHeight - int(p.height)) / 2, &Ink);
        });
    }
    if (kind == "folds") { // the block, its hidden edges drawn or not
        const auto icon = LayoutPictures(d.Rom(), "UGCEditor_DrawMenu_00",
                                         {chosen ? "UGCEditor_Icon3DPreview1^w" : "UGCEditor_Icon3DPreview0^w"}, d.Astc(), 76);
        if (!icon)
            return std::nullopt;
        return Drop(art, ShelfIconWidth, ShelfIconHeight, chosen, [&](GameArt::Canvas& c) {
            c.Lay((*icon)[0], (ShelfIconWidth - 76) / 2, (ShelfIconHeight - 76) / 2);
        });
    }
    if (kind == "brush" || kind == "gallery") { // the workshop's own pictures, brought to a button
        const char* name = kind == "brush" ? "UGCEditor_IconCategoryAtelierMake_00^w" : "UGCEditor_IconCategoryAtelierList_00^w";
        const auto icon = LayoutPictures(d.Rom(), "UGCEditor_Category_06", {name}, d.Astc(), 92);
        if (!icon)
            return std::nullopt;
        const auto& p = (*icon)[0];
        return Drop(art, ShelfIconWidth, ShelfIconHeight, false, [&](GameArt::Canvas& c) {
            c.Lay(p, (ShelfIconWidth - int(p.width)) / 2, (ShelfIconHeight - int(p.height)) / 2);
        });
    }
    if (kind == "blob") { // Button_UEColor_01: P_BaseSh_01, P_Base_02, P_Base_03, P_Color00, 110 x 94 each
        const auto rgb = unsigned(std::strtoul(tail.c_str(), nullptr, 16));
        const auto masks = LayoutMasks(d.Rom(), "Button_UEColor_01", {"BtnUEColor_00^s", "BtnUEColor_02^s"});
        const auto base = LayoutPictures(d.Rom(), "Button_UEColor_01", {"BtnUEColor_01^w"}, d.Astc());
        if (!masks || !base)
            return std::nullopt;
        GameArt::Canvas c{art, BlobWidth, BlobHeight};
        const Colour edge = chosen ? EdgeChosen : BlobEdge;
        c.Lay((*base)[0], 0, 6, &Shadow);
        c.Lay((*base)[0], 0, 0, &edge);
        Stamp(c, (*masks)[0], 0, 0, BlobWidth, 94, chosen ? RimChosen : BlobRim);
        Stamp(c, (*masks)[1], 0, 0, BlobWidth, 94, draw::Seen(rgb));
        return c.Finish();
    }
    if (kind == "field" || kind == "hue") {
        const bool bar = kind == "hue";
        Picture out{std::uint32_t(bar ? HueWidth : PickerWidth), std::uint32_t(bar ? HueHeight : PickerHeight), {}};
        out.rgba.reserve(std::size_t(out.width) * out.height * 4);
        for (std::uint32_t y = 0; y < out.height; ++y)
            for (std::uint32_t x = 0; x < out.width; ++x) {
                const float u = float(x) / float(out.width - 1), v = float(y) / float(out.height - 1);
                const auto p = bar ? PickerHue(u) : PickerAt(float(number) / 360, u, v);
                out.rgba.insert(out.rgba.end(), {p.r, p.g, p.b, 255});
            }
        return out;
    }
    if (kind == "cursor") { // P_CursorGradation_00, 32 x 32
        auto p = LayoutPictures(d.Rom(), "UGCEditor_DlgColor_00", {"UGCEditor_CursorPoint01^w"}, d.Astc(), CursorSide);
        return p ? std::optional{std::move((*p)[0])} : std::nullopt;
    }
    return std::nullopt;
}

} // namespace tlc
