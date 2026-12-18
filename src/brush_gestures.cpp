// SPDX-License-Identifier: GPL-3.0-or-later
#include "brush_gestures.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace tlc::brush {
namespace {
// The film, at 1920 x 1080: a white frame of 88 px inside, near the middle of the screen, over a blue veil.
constexpr int Side = 88, Left = 820, Right = 1030, Top = 440, Bottom = 590;
} // namespace

std::optional<Tip> FindTip(const std::uint8_t* frame) {
    if (!frame)
        return std::nullopt;
    const auto at = [&](int x, int y) { return frame + (std::size_t(y) * ScreenWidth + std::size_t(x)) * 4; };
    const auto white = [&](int x, int y) {
        const auto* p = at(x, y);
        return std::min({p[0], p[1], p[2]}) >= 215;
    };
    const auto veil = [&](int x, int y) {
        const auto* p = at(x, y);
        return p[2] >= p[0] + 40 && p[2] >= p[1] + 10;
    };
    for (int y = Top; y < Bottom; ++y)
        for (int x = Left; x < Right; ++x) {
            if (!veil(x + 8, y + Side - 8) || !white(x - 4, y + Side / 2) || veil(x - 4, y + Side / 2))
                continue;
            bool ok = veil(x + 8, y + Side / 2) && veil(x + Side / 2, y + Side - 8) && veil(x + 8, y + 10) && veil(x + Side - 8, y + Side - 8);
            for (int i = 10; ok && i < Side; i += 12) // the frame; its upper right is under the pencil
                ok = white(x - 4, y + i) && white(x + i, y + Side + 2) && (i < 40 ? white(x + Side + 3, y + Side - i) && white(x + i, y - 4) : true);
            if (!ok)
                continue;
            // The pencil's body across the corner: grey or white, never the veil nor grass.
            int body = 0, bright = 0;
            for (const auto& [dx, dy] : {std::pair{Side - 18, 20}, {Side - 10, 13}, {Side - 3, 8}}) {
                const auto* p = at(x + dx, y + dy);
                const int low = std::min({p[0], p[1], p[2]}), high = std::max({p[0], p[1], p[2]});
                body += low >= 145 && high - low <= 40, bright += low >= 240;
            }
            if (body < 2)
                return std::nullopt;
            return Tip{x, y, bright >= 2};
        }
    return std::nullopt;
}
std::optional<Tip> TipOf(const std::uint8_t* frame) {
    return frame && SightOf(frame).mode == EditMode::Brush ? FindTip(frame) : std::nullopt;
}

pad::Step Stroke::LookStep() {
    return pad::Ask([this, alive = std::weak_ptr<bool>(alive_)](const pad::Picture& p, pad::Driver& pad) {
        const auto same = alive.lock();
        return same && *same ? Look(p, pad) : pad::Verdict::Stop;
    }, pad::In(Screen::Building), pad::StepLimit, BrushSettle);
}

void Stroke::Down(pad::Driver& pad, pad::Owner owner, pad::Us now, int x, int y) {
    Up(pad);
    if (!enabled_ || owner == pad::Owner::None)
        return;
    alive_ = std::make_shared<bool>(true);
    owner_ = owner, held_ = true, x_ = x, y_ = y;
    arrived_ = paint_; // the cell it is on already
    if (paint_)
        Go(pad, now);
}
void Stroke::Move(pad::Driver& pad, pad::Us now, int x, int y) {
    if (!held_)
        return;
    // Four ways only, the longer one first: a slope makes stairs, as a path does.
    while (std::max(std::abs(x - x_), std::abs(y - y_)) >= CellSide && way_.size() < std::size_t(MostAhead)) {
        if (std::abs(x - x_) >= std::abs(y - y_))
            way_.push_back(x < x_ ? pad::Key::Left : pad::Key::Right), x_ += x < x_ ? -CellSide : CellSide;
        else
            way_.push_back(y < y_ ? pad::Key::Up : pad::Key::Down), y_ += y < y_ ? -CellSide : CellSide;
    }
    if (!way_.empty() && !pad.Busy())
        Go(pad, now);
}
void Stroke::Up(pad::Driver& pad) {
    if (held_ && pad.Running() == owner_)
        pad.Stop(pad::Why::Player);
    held_ = arrived_ = false;
    way_.clear();
    *alive_ = false;
}
void Stroke::Go(pad::Driver& pad, pad::Us now) {
    if (!pad.Start(owner_, now, now, {LookStep()}, 60'000 * pad::Ms))
        Up(pad);
}

// Every cell begins with a picture: no press without the brush on it, and "A" on none but that one.
pad::Verdict Stroke::Look(const pad::Picture& picture, pad::Driver& pad) {
    if (!held_)
        return pad::Verdict::Stop;
    if (sample_ != picture.sample)
        return pad::Verdict::Wait; // of the past
    if (!brush_) {
        Up(pad); // a new touch only
        return pad::Verdict::Stop;
    }
    std::vector<pad::Step> steps;
    if (std::exchange(arrived_, false) && paint_)
        steps.push_back(pad::Tap(pad::Key::A, pad::In(Screen::Building)));
    if (!way_.empty()) {
        steps.push_back(pad::Tap(way_.front(), pad::In(Screen::Building)));
        way_.pop_front();
        arrived_ = true;
    } else if (steps.empty()) {
        return pad::Verdict::Done; // the finger rests: its next move begins again
    }
    steps.push_back(LookStep());
    return pad.Then(owner_, std::move(steps)) ? pad::Verdict::Next : pad::Verdict::Stop;
}

} // namespace tlc::brush
