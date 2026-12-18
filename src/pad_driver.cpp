// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_driver.h"

#include <algorithm>
#include <utility>

namespace tlc::pad {

const KeyName& NameOf(Key key) {
    static constexpr std::array<KeyName, std::size_t(Key::Count)> Names{{
        {"pad.a", "pad.press.a", "A"},
        {"pad.b", "pad.press.b", "B"},
        {"pad.x", "pad.press.x", "X"},
        {"pad.y", "pad.press.y", "Y"},
        {"pad.l", "pad.press.l", "L"},
        {"pad.r", "pad.press.r", "R"},
        {"pad.zl", "pad.press.zl", "ZL"},
        {"pad.zr", "pad.press.zr", "ZR"},
        {"pad.up", "pad.press.up", "DUp"},
        {"pad.down", "pad.press.down", "DDown"},
        {"pad.left", "pad.press.left", "DLeft"},
        {"pad.right", "pad.press.right", "DRight"},
        {"pad.stick_up", "pad.press.stick_up", "LY+"},
        {"pad.stick_down", "pad.press.stick_down", "LY-"},
        {"pad.stick_left", "pad.press.stick_left", "LX-"},
        {"pad.stick_right", "pad.press.stick_right", "LX+"},
        {"pad.stick_up_left", "pad.press.stick_up_left", "LX-LY+"},
        {"pad.stick_up_right", "pad.press.stick_up_right", "LX+LY+"},
        {"pad.stick_down_left", "pad.press.stick_down_left", "LX-LY-"},
        {"pad.stick_down_right", "pad.press.stick_down_right", "LX+LY-"},
    }};
    return Names[std::min(std::size_t(key), Names.size() - 1)];
}

const char* WhyName(Why why) {
    static constexpr std::array<const char*, 8> Names{"none",     "done",   "gave-up",  "unexpected-screen",
                                                      "too-long", "player", "replaced", "hidden"};
    return std::size_t(why) < Names.size() ? Names[std::size_t(why)] : "?";
}

Step Tap(Key key, Screens on, int hold, int gap) {
    Step s;
    s.key = key, s.on = on, s.hold = hold, s.gap = gap;
    return s;
}
Step Hold(Key key, Screens on, int ticks) {
    Step s = Tap(key, on, ticks);
    s.through = on;
    return s;
}
Step See(Screens wanted, Screens through, Us limit, Us settle) {
    Step s;
    s.on = wanted, s.through = through | wanted, s.limit = limit, s.settle = settle;
    return s;
}
Step Ask(std::function<Verdict(const Picture&, Driver&)> check, Screens through, Us limit, Us settle) {
    Step s;
    s.check = std::move(check), s.through = through, s.limit = limit, s.settle = settle;
    return s;
}

bool Driver::Allowed(const std::vector<pad::Step>& steps) {
    return std::ranges::all_of(steps, [](const pad::Step& s) {
        if (!s.key)
            return s.limit > 0 && (s.check || s.on);
        if ((s.on & Shops) && !(*s.key >= Key::Up && *s.key <= Key::Right))
            return false;
        return *s.key < Key::Count && s.on && !(*s.key == Key::A && (s.on & ~MayPressA)) && s.hold > 0 && s.hold <= (*s.key == Key::ZR ? MostViewTicks : MostTicks) &&
               s.gap >= LeastGap;
    });
}

bool Driver::Start(Owner owner, Us touch, Us now, std::vector<pad::Step> steps, Us limit) {
    if (owner == Owner::None || checking_ || steps.empty() || !Allowed(steps) || now < touch || now - touch > TouchAge ||
        (Busy() && owner_ != owner))
        return false;
    if (Busy())
        Finish(Why::Replaced);
    owner_ = owner;
    steps_.assign(std::make_move_iterator(steps.begin()), std::make_move_iterator(steps.end()));
    ends_ = now + limit;
    up_at_ = now; // only pictures asked for from now on prove anything to a look
    step_since_.reset();
    return true;
}

bool Driver::Then(Owner owner, std::vector<pad::Step> steps) {
    if (owner != owner_ || !Busy())
        return false;
    if (!Allowed(steps)) {
        if (!checking_)
            Finish(Why::GaveUp);
        else
            added_.clear(), ends_ = 0; // the check's plan ends at this tick
        return false;
    }
    for (auto& s : steps)
        checking_ ? added_.push_back(std::move(s)) : steps_.push_back(std::move(s));
    return true;
}

void Driver::Finish(Why why) {
    if (!Busy())
        return;
    last_ = {owner_, why, last_.serial + 1};
    owner_ = Owner::None;
    steps_.clear();
    added_.clear();
    step_since_.reset();
    if (down_) // not published any more: the host lets it go; the next plan waits for that
        rest_ = std::max(gap_, LeastGap);
    down_.reset();
    hold_ = 0;
}

void Driver::Stop(Why why) { Finish(why); }

void Driver::Touched(Owner by) {
    if (Busy() && owner_ != by)
        Finish(Why::Player);
}

void Driver::Step(Us now, const Picture& seen) {
    const bool slept = tick_ && now - *tick_ > Sleep;
    tick_ = now;
    if (slept)
        Finish(Why::Hidden);
    if (down_ && --hold_ <= 0) { // it was published for its last time at the tick before
        down_.reset();
        rest_ = gap_;
        up_at_ = now;
        if (!steps_.empty())
            steps_.pop_front();
        step_since_.reset();
    } else if (!down_ && rest_ > 0) {
        --rest_;
    }
    if (!Busy())
        return;
    if (now >= ends_)
        return Finish(Why::TooLong);
    if (steps_.empty())
        return Finish(Why::Done);
    auto& step = steps_.front();
    if (!step_since_)
        step_since_ = now;
    const bool fresh = seen.sample && seen.sample != sample_;
    if (step.key) {
        if (down_) { // a picture asked for since it went down, and that shows something else
            if (fresh && seen.asked_at >= *step_since_ && !Has(step.through, seen.screen))
                return Finish(Why::Unexpected);
            return;
        }
        // A is never pressed blind: on what a picture shows since the last key.
        if (!seen.sample || now - seen.asked_at > PictureAge || rest_ > 0 || (*step.key == Key::A && seen.asked_at < up_at_)) {
            if (now - *step_since_ >= step.limit)
                Finish(Why::TooLong);
            return; // no picture recent enough: wait for one
        }
        if (!Has(step.on, seen.screen))
            return Finish(Why::Unexpected);
        step_since_ = now;
        down_ = step.key, hold_ = step.hold, gap_ = step.gap;
        return;
    }
    if (now - *step_since_ >= step.limit)
        return Finish(Why::TooLong);
    if (!fresh || seen.asked_at < up_at_ + step.settle)
        return;
    sample_ = seen.sample;
    if (!Has(step.through, seen.screen))
        return Finish(Why::Unexpected);
    auto verdict = Has(step.on, seen.screen) ? Verdict::Next : Verdict::Wait;
    if (step.check) {
        const auto check = step.check; // its own copy: the queue may change under it
        checking_ = true;
        try {
            verdict = check(seen, *this);
        } catch (...) {
            verdict = Verdict::Stop;
        }
        checking_ = false;
    }
    if (ends_ == 0 || verdict == Verdict::Stop)
        return Finish(Why::GaveUp);
    if (verdict == Verdict::Done)
        return Finish(Why::Done);
    if (verdict == Verdict::Wait) {
        added_.clear();
        return;
    }
    steps_.pop_front();
    steps_.insert(steps_.begin(), std::make_move_iterator(added_.begin()), std::make_move_iterator(added_.end()));
    added_.clear();
    step_since_.reset();
}

} // namespace tlc::pad
