// SPDX-License-Identifier: GPL-3.0-or-later
#include "journal_page.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "canvas.h"
#include "profile.h"
#include "relations.h"

namespace tlc {
namespace {

using namespace draw;
using namespace journal;

constexpr const char* Head = "module:tlc:journal:";
constexpr std::size_t FirstRows = 9; // on screen before any scroll

// Raw colours of the game's panes: Button_CategoryIcon_00 for the ground, UGCEditor_UGCListAll_00 (P_Base_00) when it is
// empty, Common_NewSmall_00 (W_New_00) for what is new.
constexpr Colour Ground = Raw(255, 228, 155), GroundPrint = Raw(255, 220, 130), EmptyInk = Raw(255, 179, 48), NewRed = Raw(250, 30, 0);

void Stamp(GameArt::Canvas& c, const Mask& m, float x, float y, float w, float h, const Colour& colour) {
    c.Paint(x, y, w, h, [&](float a, float b, Colour& out) {
        out = colour;
        return m.At((a - x) / w * float(m.width), (b - y) / h * float(m.height));
    });
}

std::string Find(const Messages& words, const std::string& label, const char* plain) {
    const auto at = words.find(label);
    return UpperFirst(at == words.end() || at->second.empty() ? plain : at->second);
}
// "_00" is the feminine of a word in these languages only (GameArt's Gendered); "_01" is for one of each.
bool HasFeminine(Lang l) {
    return l == Lang::EUfr || l == Lang::USfr || l == Lang::EUes || l == Lang::USes || l == Lang::EUit || l == Lang::EUnl || l == Lang::EUde;
}
// "Mega liked / super liked": the game has one word for two steps.
std::string Half(const std::string& text, bool second) {
    const auto cut = text.find('/') != text.npos ? text.find('/') : text.find("\xEF\xBC\x8F"); // the wide slash
    if (cut == text.npos)
        return text;
    auto part = second ? text.substr(cut + (text[cut] == '/' ? 1 : 3)) : text.substr(0, cut);
    const auto from = part.find_first_not_of(' '), to = part.find_last_not_of(' ');
    return from == part.npos ? text : UpperFirst(part.substr(from, to - from + 1));
}

struct TieLook {
    Relation tie;
    const char* label;
    Word plain;
};
std::optional<TieLook> TieOf(Kind kind) {
    switch (kind) {
    case Kind::Friends: return TieLook{Relation::Friend, "Relation/Pair_Friend", Word::TieFriend};
    case Kind::Lovers: return TieLook{Relation::Lover, "Relation/Pair_Lover", Word::TieLover};
    case Kind::Married: return TieLook{Relation::Couple, "Relation/Pair_Couple", Word::TieCouple};
    case Kind::ExFriends: return TieLook{Relation::ExFriend, "Relation/Pair_ExFriend", Word::TieExFriend};
    case Kind::ExLovers: return TieLook{Relation::ExLover, "Relation/Pair_ExLover", Word::TieExLover};
    case Kind::Divorced: return TieLook{Relation::Divorce, "Relation/Pair_Divorce", Word::TieDivorce};
    default: return std::nullopt;
    }
}

// What a line says under the names.
std::string Said(const PageDraw& d, const Event& e, const std::vector<const Known*>& who) {
    const auto& words = *d.Words();
    const auto lang = d.Language();
    if (const auto tie = TieOf(e.kind)) {
        std::string label = tie->label;
        if (HasFeminine(lang) && who.size() == 2 && who[0] && who[1] && (who[0]->feminine || who[1]->feminine))
            label += who[0]->feminine && who[1]->feminine ? "_00" : "_01";
        return Find(words, words.contains(label) ? label : tie->label, Say(lang, tie->plain));
    }
    switch (e.kind) {
    case Kind::Arrived: return Say(lang, Word::JournalArrived);
    case Kind::Left: return Say(lang, Word::JournalLeft);
    case Kind::Fight: return Say(lang, Word::Fight);
    case Kind::Together: return Say(lang, Word::JournalTogether);
    case Kind::Moved: return Say(lang, Word::JournalMoved);
    case Kind::Building: return Say(lang, Word::JournalBuilding);
    case Kind::Level: { // as the sheet writes it: kept from 0, shown from 1
        auto text = Find(words, "MiiTouch_MiiProfile_00/SatisfyLevel", Say(lang, Word::Level));
        if (const auto tag = text.find('\x01'); tag != text.npos)
            text.resize(tag);
        return text + std::to_string(std::int64_t{e.thing} + 1);
    }
    case Kind::Food: {
        const auto taste = Taste(e.taste);
        const bool good = taste == Taste::UltraBest || taste == Taste::Best;
        return Half(good ? Find(words, "MiiTouch_MiiProfile_00/T_LikeFood_00", Say(lang, Word::MostLiked))
                         : Find(words, "MiiTouch_MiiProfile_00/T_Dislike_00", Say(lang, Word::Disliked)),
                    taste == Taste::Best || taste == Taste::UltraWorst);
    }
    default: return {};
    }
}

const Event* EventOf(const journal::Journal& j, std::uint32_t number) {
    const auto at = std::ranges::find(j.events, number, &Event::number);
    return at == j.events.end() || number == 0 ? nullptr : &*at;
}
std::optional<std::uint32_t> SlotOf(const journal::Journal& j, Id id) {
    const auto at = std::ranges::find(j.last->people, id, &Person::id);
    return at == j.last->people.end() ? std::nullopt : std::optional{at->slot};
}

} // namespace

// ---- The save ------------------------------------------------------------------------------------
void JournalPage::Save(const PageSave& save) {
    if (auto facts = FactsFrom(save.island, save.player, save.mii)) // else what it had stays
        Give(std::move(*facts));
}
void JournalPage::Give(Facts facts) {
    std::scoped_lock lock{mutex_};
    facts_ = std::make_shared<const Facts>(std::move(facts));
    work_ = true;
}

void JournalPage::Work(const std::filesystem::path& folder) {
    std::shared_ptr<const Facts> facts;
    std::shared_ptr<const Foods> foods;
    std::uint32_t seen = 0;
    std::uint64_t seen_on = 0;
    {
        std::scoped_lock lock{mutex_};
        facts = facts_, foods = foods_, seen = seen_, seen_on = seen_on_;
        work_ = false;
    }
    if (!facts)
        return;
    if (!mine_.last || mine_.last->island != facts->island) { // each island has its own
        mine_ = Load(folder, facts->island).value_or(journal::Journal{});
        taken_ = nullptr;
        written_.clear();
    }
    if (facts != taken_ || (foods && !fed_)) { // the same save again once the foods are known: only they are news
        Take(mine_, *facts, foods.get());
        taken_ = facts, fed_ = foods != nullptr;
    }
    if (seen_on == facts->island)
        mine_.opened = std::max(mine_.opened, seen);
    if (auto bytes = Write(mine_); bytes != written_ && Store(folder, mine_))
        written_ = std::move(bytes);
    auto next = std::make_shared<const journal::Journal>(mine_);
    std::scoped_lock lock{mutex_};
    shown_ = std::move(next);
}

std::shared_ptr<const journal::Journal> JournalPage::Current() const {
    std::scoped_lock lock{mutex_};
    return shown_;
}

// ---- The tick ------------------------------------------------------------------------------------
void JournalPage::Arrange(const PageTick& t, const journal::Journal& of) {
    rows_.clear();
    std::vector<const Event*> order;
    for (const auto& e : of.events)
        order.push_back(&e);
    // The last day first; in it, what is known to be of that day, then what is only known to be since another.
    std::ranges::sort(order, [](const Event* a, const Event* b) {
        const auto rank = [](const Event* e) { return std::tuple{e->day, e->since, e->at, e->number}; };
        return rank(a) > rank(b);
    });
    const auto end = ":" + std::to_string(int(t.lang));
    char text[96];
    const Event* before = nullptr;
    for (const auto* e : order) {
        if (rows_.size() + 2 > std::size_t(MaxRows))
            break;
        if (!before || before->day != e->day || before->since != e->since) {
            std::snprintf(text, sizeof text, "%sday:%d:%d", Head, int(e->day), int(e->since));
            rows_.push_back({text + end, 0});
        }
        before = e;
        std::uint64_t h = 0xCBF29CE484222325ull;
        const auto mix = [&](std::uint64_t v) { h = (h ^ v) * 0x100000001B3ull; };
        mix(std::uint64_t(e->at)), mix(e->thing);
        for (const auto id : e->who) {
            const auto slot = SlotOf(of, id);
            const auto* known = of.Find(id);
            mix(slot ? *slot : 255u), mix(slot && t.Lives(*slot, known ? known->name : "") ? t.FaceKey(*slot) : 0), mix(known ? Murmur3(known->name) : 0);
        }
        std::snprintf(text, sizeof text, "%sline:%u:%08x", Head, unsigned(e->number), unsigned(h ^ h >> 32));
        rows_.push_back({text + end, e->number});
    }
}

bool JournalPage::Loaded(const PageTick& t) const {
    return t.generation == 0 || (arranged_ && std::ranges::all_of(opening_, [&](const auto& key) { return t.Here(key); }));
}

void JournalPage::Publish(PageTick& t) {
    std::shared_ptr<const journal::Journal> of;
    bool foods = false, wake = false, fresh = false;
    {
        std::scoped_lock lock{mutex_};
        of = shown_, foods = foods_ != nullptr, wake = work_;
        if (of && t.shown && (seen_on_ != of->last->island || seen_ != of->Newest())) { // on screen: nothing is new any more
            seen_on_ = of->last->island, seen_ = of->Newest();
            wake = work_ = true;
        }
        fresh = of && of->Fresh() && !(seen_on_ == of->last->island && seen_ >= of->Newest());
    }
    if (wake)
        t.Wake();
    // The game's tables are slow to read: asked for once the map is there.
    if (t.art && !foods && t.island != 0)
        t.Text("journal.foods", std::string(Head) + "foods" + t.Tag());

    opening_.clear();
    const bool ready = t.art && of;
    t.I64("journal.can_open", ready);
    if (!ready) {
        was_shown_ = t.shown;
        return;
    }
    t.Text("journal.open_src", std::string(Head) + (fresh ? "open:1" : "open:0"));
    const int f = motion::FramesOf(t.now - press_at_);
    const bool pressed = press_at_ != 0 && f < motion::Last(motion::ShelfPress);
    t.I64("journal.open_s", pressed ? motion::At(motion::ShelfPress, f) : 1000);
    t.I64("journal.open_x", t.can_build ? 0 : ButtonPitch);

    std::uint64_t look = 0xCBF29CE484222325ull ^ std::uint64_t(t.lang);
    for (const auto& p : of->last->people)
        look = (look ^ (t.Lives(p.slot, p.name) ? t.FaceKey(p.slot) : 0) ^ p.slot) * 0x100000001B3ull;
    if (of != arranged_ || look != arranged_for_) {
        arranged_ = of, arranged_for_ = look;
        Arrange(t, *of);
    }
    if (t.shown && !was_shown_)
        ++opened_; // from the top each time
    was_shown_ = t.shown;
    t.I64("journal.opened", opened_);
    t.I64("journal.empty", rows_.empty());
    const bool drawn = t.shown || t.coming;
    t.I64("journal.count", drawn ? std::int64_t(rows_.size()) : 0);
    char name[32];
    for (std::size_t i = 0; i < rows_.size() && (drawn || i < FirstRows); ++i) {
        std::snprintf(name, sizeof name, "journal.t%zu", i);
        t.Text(name, rows_[i].key);
        if (i < FirstRows)
            opening_.push_back(rows_[i].key);
    }
    opening_.push_back(std::string(Head) + (rows_.empty() ? "empty" : "paper"));
}

bool JournalPage::Act(PageTick& t, std::string_view action, std::int64_t argument) {
    if (action == "journal_open") {
        if (!Current())
            return false;
        press_at_ = t.now;
        t.Open(nav::Journal);
        return true;
    }
    if ((action != "journal_first" && action != "journal_second") || !arranged_ || argument < 0 || std::size_t(argument) >= rows_.size())
        return false;
    const auto* e = EventOf(*arranged_, rows_[std::size_t(argument)].event);
    if (!e)
        return false;
    if (e->kind == Kind::Building) {
        if (const auto& all = arranged_->last->buildings)
            for (const auto& b : *all)
                if (b.actor == e->thing && b.cell) {
                    t.Locate(*b.cell);
                    return true;
                }
        return false;
    }
    // The one under the finger, else the first who still lives here.
    std::vector<Id> who = e->who;
    if (action == "journal_second" && who.size() > 1)
        std::swap(who[0], who[1]);
    for (const auto id : who)
        if (const auto slot = SlotOf(*arranged_, id))
            return t.GoTo(*slot);
    return false;
}

// ---- The pictures ---------------------------------------------------------------------------------
Picture JournalPage::DrawLine(const PageDraw& d, const journal::Journal& of, const Event& e) const {
    const auto& art = d.Art();
    const auto lang = d.Language();
    GameArt::Canvas c{art, RowWidth, RowHeight};
    c.Box(art.MiddleCorner(), 5, 7, RowWidth - 10, RowHeight - 12, Shadow);
    c.Box(art.MiddleCorner(), 4, 4, RowWidth - 8, RowHeight - 12, White);
    constexpr float Middle = 4 + (RowHeight - 12) / 2.f, Right = RowWidth - 24;

    std::vector<const Known*> who;
    for (const auto id : e.who)
        who.push_back(of.Find(id));
    const auto face = [&](std::size_t i, float x, std::size_t ring) {
        const auto slot = SlotOf(of, e.who[i]);
        // The page may be one save ahead of the pictures, or behind: no face rather than that of who took the place.
        const auto p = art.FacePicture(slot && d.Lives(*slot, who[i] ? who[i]->name : "") ? d.Face(*slot) : nullptr, ring, FaceSide);
        c.Lay(p, int(x) - int(p.width) / 2, int(Middle) - int(p.height) / 2);
    };
    const auto tie = TieOf(e.kind);
    const std::size_t ring = tie ? std::size_t(tie->tie) : GameArt::RingWhite;
    const std::size_t mine = e.kind == Kind::Arrived ? std::min<std::size_t>(who.size(), 1) : who.size(); // then come the parents
    for (std::size_t i = 0; i < mine; ++i)
        face(i, float(FaceLeft + int(i) * FacePitch), ring);

    std::string title;
    for (std::size_t i = 0; i < mine; ++i)
        title += (i == 0 ? "" : mine == 2 ? " & " : ", ") + (who[i] ? who[i]->name : std::string("?"));
    const auto lay = [&](const Picture& p, float x) { c.Lay(p, int(x) - int(p.width) / 2, int(Middle) - int(p.height) / 2); };
    const auto tables = e.kind == Kind::Building || e.kind == Kind::Food ? d.Tables() : nullptr;
    const auto* thing = !tables ? nullptr : tables->Find(e.kind == Kind::Food ? Shelf::Food : Shelf::MapObject, e.thing);
    const auto thing_name = thing && thing->name ? ShownName(*thing->name) : std::nullopt;
    const auto icons = d.Icons();
    const auto path = thing ? IconPath(*thing) : std::nullopt;
    const auto icon = path && icons ? icons(*path, 80) : nullptr;

    float left = float(FaceLeft + std::max<int>(int(mine), 1) * FacePitch) - FacePitch / 2.f + 8, right = Right;
    if (e.kind == Kind::Building) {
        if (icon)
            lay(*icon, FaceLeft);
        else
            left = FaceLeft - FacePitch / 2.f + 8; // no picture: no empty place for it
        title = thing_name.value_or("");
    } else if (e.kind == Kind::Food) {
        if (icon)
            lay(*icon, Right - 40), right -= 96;
        const auto name = thing_name.value_or(Say(lang, Word::NameUnavailable));
        const float wide = std::min(c.Width(name, 0.55f * 48), 420.f);
        c.Text(right, Middle, name, {0.55f, Ink}, 2, 420);
        right -= wide + 24;
    } else if (e.kind == Kind::Arrived && who.size() > mine) { // whose child they are, as their own sheet says
        for (std::size_t i = who.size(); i-- > mine; right -= FacePitch)
            face(i, right - FaceSide / 2.f, std::size_t(Relation::Parent));
        const bool f = who[0] && who[0]->feminine && HasFeminine(lang);
        const auto said = Find(*d.Words(), f ? "Relation/Child_00" : "Relation/Child", Say(lang, Word::TieChild));
        c.Text(right - 12, Middle, said, {0.5f, Grey}, 2, 260);
        right -= 284;
    } else if (e.kind == Kind::Level || e.kind == Kind::Moved || e.kind == Kind::Together || e.kind == Kind::Arrived) {
        if (e.kind == Kind::Level) {
            if (const auto p = LayoutPictures(d.Rom(), "Menu_PointChange_00", {"LevelUpMark_L^w"}, d.Astc(), 84))
                lay((*p)[0], Right - 42);
        } else if (e.kind == Kind::Arrived) {
            if (const auto p = LayoutPictures(d.Rom(), "Island_Menu_00", {"IconAddMii^w"}, d.Astc(), 72))
                lay((*p)[0], Right - 42);
        } else if (const auto m = LayoutMasks(d.Rom(), "Button_MiiList_00", {"IconHouse_00^s"})) {
            Stamp(c, (*m)[0], Right - 74, Middle - 32, 64, 64, Ink);
        }
        right -= 100;
    }
    const float wide = right - left;
    if (title.empty()) { // a building whose name the game writes with something in it
        c.Text(left, Middle, Said(d, e, who), {0.62f, Ink}, 0, wide);
    } else {
        c.Text(left, Middle - 18, title, {0.62f, Ink}, 0, wide);
        c.Text(left, Middle + 20, Said(d, e, who), {0.46f, Grey}, 0, wide);
    }
    return c.Finish();
}

std::optional<Picture> JournalPage::Draw(const PageDraw& d, const std::string& rest) {
    const auto& art = d.Art();
    if (rest == "foods") { // no picture: the one place where the game's tables can be had
        const auto tables = d.Tables();
        if (!tables || !tables->Has(Shelf::Food))
            return std::nullopt;
        auto foods = std::make_shared<Foods>();
        for (const auto& item : tables->Items())
            if (item.shelf == Shelf::Food && item.save_index)
                foods->emplace(item.hash, *item.save_index);
        std::scoped_lock lock{mutex_};
        foods_ = std::move(foods);
        work_ = true;
        return Picture{2, 2, ByteVector(16)};
    }
    if (rest == "paper") {
        GameArt::Canvas c{art, PaperWidth, PaperHeight};
        c.Box(art.CardCorner(), 4, 10, PaperWidth - 8, PaperHeight - 14, Shadow);
        c.Box(art.CardCorner(), 4, 4, PaperWidth - 8, PaperHeight - 14, White);
        constexpr float In = 14, Wide = PaperWidth - 2 * In, High = PaperHeight - 2 * In - 4;
        c.Paint(In, In, Wide, High, [&](float x, float y, Colour& out) {
            out = Mix(Ground, GroundPrint, c.Pattern(x - In, y - In, 1.5f, 0, 0.1f));
            return GameArt::Canvas::Window(art.CardCorner(), x - In, y - In, Wide, High);
        });
        return c.Finish();
    }
    if (!art.HasItems())
        return std::nullopt;
    if (rest == "empty") { // the book alone, pale: there is nothing to say yet
        const auto book = LayoutMasks(d.Rom(), "Menu_Item_00", {"IconCatBook^s"});
        if (!book)
            return std::nullopt;
        GameArt::Canvas c{art, 320, 320};
        Stamp(c, (*book)[0], 0, 0, 320, 320, EmptyInk);
        return c.Finish();
    }
    if (rest == "open:0" || rest == "open:1") {
        const auto book = LayoutMasks(d.Rom(), "Menu_Item_00", {"IconCatBook^s"});
        if (!book)
            return std::nullopt;
        GameArt::Canvas c{art, ShelfIconWidth, ShelfIconHeight};
        c.Lay(art.RoundButton((*book)[0], false), 0, 0);
        if (rest.back() == '1') // L_New_00 as on a thing of Menu_Item_00: one pixel of shadow, then the dot
            if (const auto dot = LayoutMasks(d.Rom(), "Common_NewSmall_00", {"New_00_00^s", "New_00_01^s"})) {
                constexpr float Side = 32 * 0.92f, X = 70, Y = 8;
                const auto disc = [&](const Mask& m, float x, float y, const Colour& colour) {
                    c.Paint(x, y, Side, Side, [&](float a, float b, Colour& out) {
                        out = colour;
                        return GameArt::Canvas::Window(m, (a - x) * 32 / Side, (b - y) * 32 / Side, 32, 32);
                    });
                };
                disc((*dot)[1], X + 1, Y + 1.3f, Shadow);
                disc((*dot)[0], X, Y, NewRed);
            }
        return c.Finish();
    }
    int a = 0, b = 0;
    if (std::sscanf(rest.c_str(), "day:%d:%d", &a, &b) == 2) {
        const auto from = DateOf(b), to = DateOf(a); // some time between two saves: both days are said
        const auto text = DayRange(d.Language(), from.day, from.month, to.day, to.month);
        GameArt::Canvas c{art, RowWidth, RowHeight};
        c.Text(20, RowHeight - 34, text, {0.62f, Ink}, 0, RowWidth - 40);
        return c.Finish();
    }
    unsigned number = 0;
    if (std::sscanf(rest.c_str(), "line:%u:", &number) == 1) {
        const auto of = Current();
        const auto* e = of ? EventOf(*of, number) : nullptr;
        return e ? std::optional{DrawLine(d, *of, *e)} : std::nullopt;
    }
    return std::nullopt;
}

} // namespace tlc
