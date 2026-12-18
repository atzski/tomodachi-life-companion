// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_page.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace tlc {
namespace {

using pad::Key;
using pad::Ms;
using pad::Owner;
using pad::Us;

constexpr const char* Prefix = "module:tlc:build:";
constexpr Us Moment = 1500 * Ms;    // the game between two of its screens: what it showed still counts (ours)
constexpr Us NoPicture = 2500 * Ms; // none came for so long: nothing is known any more (ours)
constexpr Us TryAgain = 3000 * Ms;
constexpr Us Newer = 3000 * Ms;     // a number just seen in the picture: what was read of the game may be older (ours)
constexpr Us Settle = 350 * Ms;     // after a key that changes the screen, before it is looked at (to be measured)
constexpr int LongPush = 120, ShortPush = 6; // ticks of a push: straight on; a step of a slanted way
constexpr double Slant = .35;       // of the smaller side to the larger: under it, straight on
constexpr std::size_t MostQueued = 4;
constexpr pad::Screens Building = pad::In(Screen::Building);

std::string Hex(std::uint32_t v) {
    char t[12];
    std::snprintf(t, sizeof t, "%08x", unsigned(v));
    return t;
}
std::string Name(const char* stem, std::size_t i, const char* tail) {
    return std::string("build.") + stem + std::to_string(i) + tail;
}

} // namespace

const BuildPage::Thing* BuildPage::Ready::Find(std::uint32_t key) const {
    const auto at = std::ranges::find(things, key, [](const Thing& t) { return t.drawer.key; });
    return at == things.end() ? nullptr : &*at;
}
int BuildPage::Left(const Thing& thing) const {
    const auto at = seen_count_.find(thing.drawer.key);
    return at == seen_count_.end() ? thing.count : at->second.count;
}
std::vector<const BuildPage::Thing*> BuildPage::Listed() const {
    std::vector<const Thing*> out;
    if (ready_)
        for (const auto& t : ready_->things) // one that has run out keeps its place until the next save
            if ((t.count > 0 || t.kept) && (shelf_ == 0 || std::size_t(t.drawer.shelf) + 1 == shelf_))
                out.push_back(&t);
    return out;
}
int BuildPage::Pages() const { return std::max(1, int((Listed().size() + Cards - 1) / Cards)); }
std::uint64_t BuildPage::Written() const { return label_ ^ (count_ << 1 | count_ >> 63); }

// ---- What the game shows ---------------------------------------------------------------------------------------

void BuildPage::Look(const std::uint8_t* frame, std::uint64_t sample, std::int64_t asked_at) {
    sample_ = sample;
    asked_at_ = asked_at;
    sight_ = SightOf(frame);
    auto label = LabelOf(frame, sight_);
    auto count = CountOf(frame, sight_);
    label_ = label ? label->hash : 0;
    count_ = count ? count->hash : 0;
    if (label && !read_.contains(Written())) {
        std::scoped_lock lock{mutex_};
        asked_ = Asked{++asked_number_, Written(), std::move(*label), std::move(count), sight_.mode != EditMode::Drawer};
    }
}

EditReading BuildPage::Reading() const {
    EditReading out;
    out.sight = sight_;
    out.sample = sample_;
    if (!label_)
        return out;
    const auto at = read_.find(Written());
    out.name = at == read_.end() ? EditReading::Name::Pending : at->second.key ? EditReading::Name::Known : EditReading::Name::Strange;
    if (out.name == EditReading::Name::Known)
        out.key = *at->second.key;
    return out;
}

void BuildPage::Adopt(const PageTick& tick) {
    std::vector<std::pair<std::uint64_t, Read>> answers;
    {
        std::scoped_lock lock{mutex_};
        answers.swap(answers_);
        if (prepared_ && prepared_ != ready_ && prepared_->generation == tick.generation) {
            if (ready_ && ready_->generation == prepared_->generation) { // [LIVE] the same save, and what the game says since
                auto next = std::make_shared<Ready>(*prepared_);
                for (auto& t : next->things)
                    if (const auto* was = ready_->Find(t.drawer.key)) {
                        t.kept = t.count == 0 && (was->count > 0 || was->kept);
                        if (placing_ == t.drawer.key && t.count < was->count)
                            placing_.reset(); // counted already
                    }
                prepared_ = ready_ = std::move(next);
                std::erase_if(seen_count_, [&](const auto& one) { return tick.now - one.second.at > Newer; });
            } else {
                ready_ = prepared_;
                seen_count_.clear(); // the save knows better
            }
        }
    }
    if (read_.size() > 64)
        read_.clear();
    for (const auto& [written, read] : answers)
        read_[written] = read;
}

void BuildPage::Judge(PageTick& tick) {
    auto* pad = tick.Pad();
    const bool fresh = judged_ != sample_;
    judged_ = sample_;
    if (sight_.mode != EditMode::None && sample_ && tick.now - asked_at_ < NoPicture) {
        if (fresh || mode_ == EditMode::None) {
            const auto holds = [](EditMode m) { return m == EditMode::Hand || m == EditMode::Dropper; };
            if (holds(sight_.mode) && !holds(mode_) && !errand_)
                view_ = View::Pad; // taken above: the page follows
            if (!holds(sight_.mode))
                view_ = View::Tray, in_hand_.reset();
            mode_ = sight_.mode, allowed_ = sight_;
            by_us_ = false;
        }
        mode_at_ = tick.now;
    } else if (tick.now - mode_at_ > Moment) {
        mode_ = EditMode::None;
        allowed_ = {};
        view_ = View::Tray;
        in_hand_.reset();
    }
    if (tick.context.seen.screen != Screen::Building && tick.context.seen.screen != Screen::Unknown)
        by_us_ = false;
    if (placing_ && !placing_at_)
        placing_at_ = tick.now;
    if (placing_ && fresh && sample_ > placing_sample_ && sight_.mode != EditMode::None && sight_.mode != EditMode::Hand) {
        // Down: one less than the game last wrote. Never below nothing, and what it writes next wins.
        if (const auto* thing = ready_ ? ready_->Find(*placing_) : nullptr)
            seen_count_[*placing_] = {std::max(0, Left(*thing) - 1), tick.now};
        placing_.reset();
    } else if (placing_ && tick.now - *placing_at_ > 3 * Settle) {
        placing_.reset(); // still in hand: the game would not put it there
    }
    if (const auto now = Reading(); now.name == EditReading::Name::Known) {
        const auto& read = read_.at(Written());
        if (sight_.mode == EditMode::Hand) {
            if (in_hand_ != now.key && !errand_)
                view_ = View::Pad;
            in_hand_ = now.key;
            if (read.count)
                seen_count_[now.key] = {*read.count, tick.now};
        } else if (sight_.mode == EditMode::Drawer && sight_.owned) { // not the contrary: another colour may be left
            if (const auto at = seen_count_.find(now.key); at != seen_count_.end() && at->second.count == 0)
                seen_count_.erase(at);
        }
    }
    if (pad && pad->Last().serial != end_) {
        end_ = pad->Last().serial;
        if (pad->Last().owner == Owner::Build && pad->Running() != Owner::Build) {
            held_ = pad_plan_ = false;
            pushed_.reset();
            if (errand_) {
                const auto why = pad->Last().why;
                if (errand_->result == hand::Result::Taken) {
                    in_hand_ = wanted_;
                    view_ = View::Pad;
                } else if (why != pad::Why::Player && why != pad::Why::Replaced) {
                    if (errand_->result == hand::Result::NoneLeft)
                        seen_count_[wanted_] = {0, tick.now};
                    refused_ = wanted_, refused_at_ = tick.now;
                    tick.Log(errand_->result == hand::Result::NoneLeft ? "TLC build: none left" : "TLC build: not reached");
                }
                errand_.reset();
            }
        }
    }
    looking_ = tick.shown && ready_;
}

// ---- The keys --------------------------------------------------------------------------------------------------

bool BuildPage::Can(BuildTool tool) const {
    const auto& a = allowed_;
    const bool hand = mode_ == EditMode::Hand, root = mode_ == EditMode::Root;
    switch (tool) {
    case BuildTool::Undo: return root && a.undo;
    case BuildTool::Redo: return root && a.redo;
    case BuildTool::Above: return (root && a.above) || by_us_;
    case BuildTool::Back: return (hand && !a.house) || mode_ == EditMode::Dropper || mode_ == EditMode::Drawer || mode_ == EditMode::Full || mode_ == EditMode::Brush;
    case BuildTool::TurnLeft:
    case BuildTool::TurnRight: return hand && a.turn;
    case BuildTool::Dropper: return (hand || mode_ == EditMode::Dropper) && a.dropper;
    case BuildTool::PutAway: return hand && a.put_away;
    case BuildTool::Place: return hand && a.place;
    case BuildTool::Count: break;
    }
    return false;
}

// A key that changes the game's screen, or that does something else on another one ("A" buys in the drawer, "X" goes
// to the shop from there): only on a picture asked for after the touch, and nothing else before the game has settled.
bool BuildPage::Guarded(PageTick& tick, BuildTool tool) {
    const auto settled = [this](const pad::Picture&, pad::Driver&) {
        return sight_.mode == EditMode::None ? pad::Verdict::Wait : pad::Verdict::Done;
    };
    const auto guard = [this, tool, settled](const pad::Picture&, pad::Driver& pad) {
        if (sight_.mode == EditMode::None)
            return pad::Verdict::Wait;
        mode_ = sight_.mode, allowed_ = sight_;
        if (!Can(tool))
            return pad::Verdict::Stop;
        if (tool == BuildTool::Place && in_hand_)
            placing_ = in_hand_, placing_sample_ = sample_, placing_at_.reset();
        const auto key = tool == BuildTool::Back      ? Key::B
                         : tool == BuildTool::Dropper ? Key::ZR
                         : tool == BuildTool::Place   ? Key::A
                         : allowed_.moved             ? Key::Y  // "put away"
                                                      : Key::X; // "undo"
        return pad.Then(Owner::Build, {pad::Tap(key, Building), pad::Ask(settled, hand::Around, pad::StepLimit, Settle)}) ? pad::Verdict::Next
                                                                                                                         : pad::Verdict::Stop;
    };
    if (!tick.Pad()->Start(Owner::Build, tick.now, tick.now, {pad::Ask(guard, hand::Around)}))
        return false;
    pad_plan_ = false;
    return held_ = true;
}

bool BuildPage::Tool(PageTick& tick, BuildTool tool) {
    auto* pad = tick.Pad();
    if (!pad || held_ || !Can(tool))
        return false;
    // A turn, a step back: nothing it could spoil on another screen. At once, and several in a row.
    const auto quick = [&](Key key) {
        if (pad->Running() == Owner::Build && !pad_plan_)
            return pad->Left() < MostQueued && pad->Then(Owner::Build, {pad::Tap(key, Building)});
        if (!pad->Start(Owner::Build, tick.now, tick.now, {pad::Tap(key, Building)}))
            return false;
        pad_plan_ = false;
        return true;
    };
    switch (tool) {
    case BuildTool::Undo: return quick(Key::L);
    case BuildTool::Redo: return quick(Key::R);
    case BuildTool::TurnLeft: return quick(Key::L);
    case BuildTool::TurnRight: return quick(Key::R);
    case BuildTool::Above: // never captured from above: while nothing else is recognised, the same key is offered again
        return quick(Key::ZR) && ((by_us_ = !by_us_), true);
    case BuildTool::Back: return Guarded(tick, tool);
    case BuildTool::Dropper: return Guarded(tick, tool);
    case BuildTool::PutAway: return Guarded(tick, tool);
    case BuildTool::Place: return Guarded(tick, tool);
    case BuildTool::Count: break;
    }
    return false;
}

bool BuildPage::Take(PageTick& tick, std::size_t card) {
    const auto list = Listed();
    const auto at = std::size_t(page_) * Cards + card;
    auto* pad = tick.Pad();
    if (!pad || mode_ == EditMode::None || card >= Cards || at >= list.size() || held_)
        return false;
    const auto& thing = *list[at];
    if (mode_ == EditMode::Hand && !allowed_.moved && in_hand_ == thing.drawer.key) { // it is in hand already
        view_ = View::Pad;
        return true;
    }
    if (Left(thing) <= 0 || (mode_ == EditMode::Hand && allowed_.house)) // a house can only be placed
        return false;
    auto errand = std::make_shared<hand::Errand>();
    errand->target = thing.drawer.key;
    for (const auto& t : ready_->things)
        errand->things.push_back(t.drawer);
    errand->read = [this] { return Reading(); };
    if (!pad->Start(Owner::Build, tick.now, tick.now, hand::Errand::Steps(errand)))
        return false;
    pad_plan_ = false;
    errand_ = std::move(errand);
    wanted_ = thing.drawer.key;
    return true;
}

bool BuildPage::Act(PageTick& tick, std::string_view action, std::int64_t argument) {
    if (!ready_)
        return false;
    if (errand_) { // a touch anywhere stops the hand, and does nothing else but turn the page
        if (auto* pad = tick.Pad(); pad && pad->Running() == Owner::Build)
            pad->Stop(pad::Why::Player);
        errand_.reset();
        if (action != "build_shelf" && action != "build_page")
            return true;
    }
    if (action == "build_card" && argument >= 0)
        return Take(tick, std::size_t(argument));
    if (action == "build_shelf" && argument >= 0 && argument < std::int64_t(Shelves)) {
        if (shelf_ == std::size_t(argument) && view_ == View::Tray)
            tick.Same();
        if (shelf_ != std::size_t(argument))
            page_ = 0;
        shelf_ = std::size_t(argument);
        view_ = View::Tray;
        return true;
    }
    if (action == "build_page" && view_ == View::Tray && Pages() > 1) {
        page_ = int(((page_ + argument) % Pages() + Pages()) % Pages());
        return true;
    }
    if (action == "build_place")
        return Tool(tick, BuildTool::Place);
    return action == "build_tool" && argument >= 0 && argument < int(BuildTool::Count) && Tool(tick, BuildTool(argument));
}

// The finger on the pad: near its middle the cross, further the stick, towards where it is. One key at a time goes
// down: the stick has its slanted ways (pad::Key::StickUpLeft...), the cross makes them of short pushes on each side in turn.
void BuildPage::Follow(PageTick& tick) {
    auto* pad = tick.Pad();
    const double x = tick.Value("@view_touch_x:build.grip") - PadX - PadSide / 2., y = tick.Value("@view_touch_y:build.grip") - PadY - PadSide / 2.;
    const bool can = pad && tick.shown && view_ == View::Pad && !errand_ && !held_ && (mode_ == EditMode::Hand || mode_ == EditMode::Dropper);
    finger_ = can && tick.Value("@view_touch_down:build.grip") == 1 && std::isfinite(x) && std::isfinite(y);
    const double far = finger_ ? std::hypot(x, y) : 0;
    if (far < Dead) {
        finger_x_ = finger_ ? x : 0, finger_y_ = finger_ ? y : 0;
        if (pad_plan_ && pad && pad->Running() == Owner::Build)
            pad->Stop(pad::Why::Done);
        pad_plan_ = false;
        pushed_.reset();
        lean_ = 0;
        return;
    }
    tick.Moving();
    const double reach = std::min(1., (PadSide / 2. - BuildArt::KnobSide / 2.) / far);
    finger_x_ = x * reach, finger_y_ = y * reach;
    const bool stick = far >= Slow;
    const Key across = x < 0 ? stick ? Key::StickLeft : Key::Left : stick ? Key::StickRight : Key::Right;
    const Key along = y < 0 ? stick ? Key::StickUp : Key::Up : stick ? Key::StickDown : Key::Down;
    const double ax = std::abs(x), ay = std::abs(y);
    const bool straight = std::min(ax, ay) < Slant * std::max(ax, ay);
    const auto slanted = !stick || straight ? std::nullopt
                         : std::optional{y < 0 ? x < 0 ? Key::StickUpLeft : Key::StickUpRight : x < 0 ? Key::StickDownLeft : Key::StickDownRight};
    const auto next = [&] {
        Key key = ax > ay ? across : along;
        if (slanted) {
            key = *slanted;
        } else if (!straight) {
            lean_ += ax / (ax + ay);
            key = lean_ >= .5 ? across : along;
            lean_ -= lean_ >= .5 ? 1 : 0;
        }
        auto push = pad::Hold(key, Building, straight || slanted ? LongPush : ShortPush);
        push.gap = pad::LeastGap;
        pushed_ = key;
        return push;
    };
    const bool ours = pad_plan_ && pad->Running() == Owner::Build;
    const bool turned = ours && pushed_ && (slanted    ? *pushed_ != *slanted
                                            : straight ? *pushed_ != (ax > ay ? across : along)
                                                       : *pushed_ != across && *pushed_ != along);
    if (!ours || turned) {
        if (pad->Busy() && !ours)
            return; // a turn is still going down
        pad_plan_ = pad->Start(Owner::Build, tick.now, tick.now, {next()}, 60'000 * Ms);
        end_ = pad->Last().serial;
    } else if (pad->Left() < 2) {
        pad->Then(Owner::Build, {next()});
    }
}

// ---- What is published -----------------------------------------------------------------------------------------

void BuildPage::PublishTray(PageTick& tick) {
    page_ = std::clamp(page_, 0, Pages() - 1);
    const bool tray = view_ == View::Tray, live = tick.Pad() && mode_ != EditMode::None;
    const std::string tag = tick.Tag();
    const auto list = Listed();
    const auto first = std::size_t(page_) * Cards, count = tray ? std::min(Cards, list.size() - std::min(first, list.size())) : 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto& t = *list[first + i];
        const int left = Left(t);
        const bool chosen = errand_ ? wanted_ == t.drawer.key : mode_ == EditMode::Hand && in_hand_ == t.drawer.key;
        const auto look = chosen ? BuildArt::Look::Chosen : left > 0 ? BuildArt::Look::On : BuildArt::Look::Off;
        opening_.push_back(std::string(Prefix) + "card:" + Hex(t.drawer.key) + ":" + std::to_string(left) + ":" + std::to_string(int(look)) + tag);
        tick.I64(Name("k", i, ".on").c_str(), 1);
        tick.Text(Name("k", i, ".src").c_str(), opening_.back());
        // One that was not reached shakes its head once (ours).
        constexpr int Shake = 24;
        const int since = refused_ == t.drawer.key && refused_at_ >= 0 ? motion::FramesOf(tick.now - refused_at_) : Shake;
        tick.Moving(since < Shake);
        tick.I64(Name("k", i, ".x").c_str(), since < Shake ? std::lround(10 * std::sin(since * 1.05) * (Shake - since) / Shake) : 0); // added to its place
    }
    tick.I64("build.pages", tray && Pages() > 1);
    tick.Alpha("build.tray_fx", !live ? 110 : errand_ ? 190 : 255); // what the game cannot give now is pale
    for (std::size_t i = 0; i < Shelves; ++i) {
        opening_.push_back(std::string(Prefix) + "shelf:" + std::to_string(i) + ":" + (tray && i == shelf_ ? "1" : "0") + tag);
        tick.Text(Name("f", i, ".src").c_str(), opening_.back());
    }
    tick.I64("build.where", tray && !live && !by_us_);
    tick.Text("build.where.src", std::string(Prefix) + "where" + tag);
}

void BuildPage::PublishKeys(PageTick& tick) {
    const std::string tag = tick.Tag();
    const bool tray = view_ == View::Tray && tick.Pad() && !errand_;
    const auto pill = [&](const std::string& name, bool on, std::initializer_list<std::pair<BuildTool, BuildArt::Look>> tools) {
        std::string key = std::string(Prefix) + "pill";
        for (const auto& [tool, look] : tools)
            key += ":" + std::to_string(int(tool) * 4 + int(look));
        tick.Text(("build." + name + ".src").c_str(), key + tag);
        tick.I64(("build." + name).c_str(), on);
    };
    using L = BuildArt::Look;
    const bool undo = Can(BuildTool::Undo), redo = Can(BuildTool::Redo);
    pill("past", tray && (undo || redo), {{BuildTool::Undo, undo ? L::On : L::Off}, {BuildTool::Redo, redo ? L::On : L::Off}});
    pill("above", tray && Can(BuildTool::Above), {{BuildTool::Above, by_us_ ? L::Chosen : L::On}});
    pill("close", tray && Can(BuildTool::Back), {{BuildTool::Back, L::On}});
}

void BuildPage::PublishPad(PageTick& tick) {
    const bool on = view_ == View::Pad;
    tick.I64("build.pad", on);
    tick.I64("build.knob", on && finger_);
    if (!on)
        return;
    const std::string tag = tick.Tag();
    const bool dropper = mode_ == EditMode::Dropper;
    const auto* thing = in_hand_ && ready_ ? ready_->Find(*in_hand_) : nullptr;
    const auto count = thing ? seen_count_.find(thing->drawer.key) : seen_count_.end();
    tick.Text("build.pad.src", std::string(Prefix) + "pad:" + Hex(thing ? thing->drawer.key : 0) + ":" +
                                   std::to_string(count != seen_count_.end() ? count->second.count : -1) + ":" + (dropper ? "1" : "0") + tag);
    tick.I64("build.knob.x", std::lround(finger_x_)); // added to its place, the middle of the pad
    tick.I64("build.knob.y", std::lround(finger_y_));
    for (const auto tool : {BuildTool::Back, BuildTool::TurnLeft, BuildTool::TurnRight, BuildTool::Dropper, BuildTool::PutAway, BuildTool::Place}) {
        // What comes and goes from one cell to the next keeps its place, pale; what this state has not is not there.
        const bool can = Can(tool), kept = !dropper && (tool == BuildTool::Place || tool == BuildTool::PutAway || tool == BuildTool::TurnLeft || tool == BuildTool::TurnRight);
        tick.I64(Name("p", std::size_t(tool), ".on").c_str(), can || kept);
        const auto look = !can ? BuildArt::Look::Off : dropper && tool == BuildTool::Dropper ? BuildArt::Look::Chosen : BuildArt::Look::On;
        tick.Text(Name("p", std::size_t(tool), ".src").c_str(),
                  std::string(Prefix) + "plate:" + std::to_string(int(tool == BuildTool::PutAway && !allowed_.moved ? BuildTool::Undo : tool)) + ":" + std::to_string(int(look)) + tag);
    }
}

bool BuildPage::Loaded(const PageTick& tick) const {
    return ready_ && !opening_.empty() && std::ranges::all_of(opening_, [&](const auto& key) { return tick.Here(key); });
}

void BuildPage::Publish(PageTick& tick) {
    opening_.clear();
    Adopt(tick);
    // The tables are read on the asset worker: asked through an empty picture, again every few seconds until they are
    // there. Only once the page is wanted: they are not cheap.
    std::uint32_t version = 0;
    {
        std::scoped_lock lock{mutex_};
        version = raw_ && raw_->generation == tick.generation ? raw_->version : 0;
    }
    const bool behind = tick.art && (tick.shown || tick.coming) && tick.generation != 0 &&
                        (!ready_ || ready_->generation != tick.generation || ready_->version != version);
    tick.I64("build.asks", behind);
    if (behind) {
        if (tries_ == 0 || version != asked_version_ || tick.now - tried_at_ > TryAgain)
            ++tries_, tried_at_ = tick.now, asked_version_ = version;
        const auto key = std::string(Prefix) + "base:" + std::to_string(tick.generation) + ":" + std::to_string(tries_) + tick.Tag();
        tick.Text("build.base.src", key);
        if (!ready_)
            opening_.push_back(key);
    }
    Judge(tick);
    std::uint32_t number = 0; // a name to read goes the same way
    {
        std::scoped_lock lock{mutex_};
        number = asked_ ? asked_->number : 0;
    }
    const bool reads = tick.art && tick.shown && ready_ && number;
    tick.I64("build.reads", reads);
    if (reads)
        tick.Text("build.read.src", std::string(Prefix) + "read:" + std::to_string(number) + tick.Tag());
    const bool works = tick.art && ready_;
    tick.I64("build.works", works);
    Follow(tick);
    if (!works)
        return;
    PublishTray(tick);
    PublishKeys(tick);
    PublishPad(tick);
    tick.F64("build.one", 1);
    tick.F64("build.half", .5);
}

} // namespace tlc
