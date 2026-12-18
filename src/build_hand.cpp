// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_hand.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace tlc::hand {

using pad::Key;
using pad::Verdict;

std::vector<pad::Step> Errand::Steps(std::shared_ptr<Errand> errand) {
    return {pad::Ask([errand](const pad::Picture&, pad::Driver& pad) { return errand->Look(pad, errand); }, Around)};
}

Verdict Errand::Give(Result why) {
    result = why;
    return Verdict::Stop;
}
const DrawerThing* Errand::Find(std::uint32_t key) const {
    const auto at = std::ranges::find(things, key, &DrawerThing::key);
    return at == things.end() ? nullptr : &*at;
}
int Errand::Distance(const DrawerThing& from, const DrawerThing& to) const {
    if (from.sort == to.sort)
        return from.key < to.key ? 1 : -1; // beside it, on a side the table does not say
    const int low = std::min(from.sort, to.sort), high = std::max(from.sort, to.sort);
    int n = 1;
    for (const auto& t : things)
        n += t.listed && t.shelf == to.shelf && t.sort > low && t.sort < high;
    return from.sort < to.sort ? n : -n;
}
Verdict Errand::Press(pad::Driver& pad, const std::shared_ptr<Errand>& self, Key key, int times) {
    std::vector<pad::Step> steps;
    for (int i = 0; i < times; ++i)
        steps.push_back(pad::Tap(key, pad::In(Screen::Building)));
    steps.push_back(pad::Ask([self](const pad::Picture&, pad::Driver& p) { return self->Look(p, self); }, Around, pad::StepLimit, DrawerSettle));
    return pad.Then(pad::Owner::Build, std::move(steps)) ? Verdict::Next : Give(Result::Lost);
}

Verdict Errand::Look(pad::Driver& pad, const std::shared_ptr<Errand>& self) {
    const auto* to = Find(target);
    if (!to || ++looks_ > MostLooks)
        return Give(Result::Lost);
    const auto now = read();
    const auto& s = now.sight;
    switch (s.mode) {
    case EditMode::None: return Verdict::Wait; // the step's own limit counts
    case EditMode::Hand:
        if (now.name == EditReading::Name::Pending)
            return Verdict::Wait;
        if (!s.moved && now.name == EditReading::Name::Known && now.key == target) {
            result = Result::Taken;
            return Verdict::Done;
        }
        if (pressed_a_) // something else came: it is the player's to see
            return Give(Result::Lost);
        [[fallthrough]];
    case EditMode::Dropper:
    case EditMode::Brush:
    case EditMode::Full: return ++left_ > 3 ? Give(Result::Lost) : Press(pad, self, Key::B);
    case EditMode::Root:
        if (pressed_a_ || ++opened_ > 2)
            return Give(Result::Lost);
        return Press(pad, self, Key::X);
    case EditMode::Drawer: break;
    }
    if (pressed_a_) // it is going away; or the game refused
        return ++after_ > 3 ? Give(Result::Lost) : Verdict::Wait;
    const int want = int(to->shelf);
    if (!s.open[std::size_t(want)] || s.shelf < 0)
        return Give(Result::Lost);
    if (s.shelf != want) {
        if (++shelves_ > 4)
            return Give(Result::Lost);
        int n = 0; // those that cannot be chosen are passed over (not proven: the next look says)
        for (int i = std::min(s.shelf, want); i < std::max(s.shelf, want); ++i)
            n += s.open[std::size_t(s.shelf < want ? i + 1 : i)];
        from_.reset(), way_ = 0;
        return Press(pad, self, s.shelf < want ? Key::R : Key::L, std::max(1, n));
    }
    if (s.slot < 0 && ++empty_ < 3) // its things are still coming up (film: a third of a second)
        return Verdict::Wait;
    if (s.slot < 0) // the hand is on the way to the shop, over the elements: or there is none
        return ++blind_ > 2 ? Give(Result::NoneLeft) : Press(pad, self, Key::Down);
    empty_ = 0;
    if (now.name == EditReading::Name::Pending)
        return Verdict::Wait;
    const auto* at = now.name == EditReading::Name::Known ? Find(now.key) : nullptr;
    if (!at || at->shelf != to->shelf) { // a name that cannot be read: past it, one at a time
        if (++blind_ > 6)
            return Give(Result::Lost);
        return Press(pad, self, way_ < 0 ? Key::Left : Key::Right);
    }
    if (at->key == target) {
        if (s.owned && !s.buy) {
            pressed_a_ = true;
            return Press(pad, self, Key::A);
        }
        // None left of this one. Its other colours have the same name: beside it, if they are there at all. Further
        // the way it came, then back over them all.
        if (++spent_ > 2 * to->colours + 2 || to->colours < 2)
            return Give(Result::NoneLeft);
        way_ = way_ ? way_ : 1;
        if (!back_ && spent_ > to->colours)
            back_ = true, way_ = -way_;
        from_ = at->key;
        return Press(pad, self, way_ < 0 ? Key::Left : Key::Right);
    }
    if (spent_) { // the end of them
        if (std::exchange(back_, true))
            return Give(Result::NoneLeft);
        way_ = -way_;
        return Press(pad, self, way_ < 0 ? Key::Left : Key::Right);
    }
    // The table says which way and how far. It did not move: the end of the list, a press that was lost, another of its
    // colours. Too often, or past the thing again and again: the drawer has another order, so always the same way from
    // there, one at a time.
    const int distance = Distance(*at, *to), way = distance < 0 ? -1 : 1;
    still_ = from_ == at->key ? still_ + 1 : 0;
    if (still_ > 1 + at->colours) {
        if (forced_)
            return Give(Result::Lost); // its end too
        forced_ = -way_, still_ = 0;
    }
    if (way_ && !forced_ && way != way_ && ++turns_ >= 3)
        forced_ = way_;
    if (forced_ && ++blind_ > int(things.size()) + 8)
        return Give(Result::Lost);
    const int go = forced_ ? forced_ : way, step = forced_ || turns_ ? 1 : std::min(std::abs(distance), MostBurst);
    from_ = at->key, way_ = go;
    return Press(pad, self, go < 0 ? Key::Left : Key::Right, step);
}

} // namespace tlc::hand
