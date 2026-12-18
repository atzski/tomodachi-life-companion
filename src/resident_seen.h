// SPDX-License-Identifier: GPL-3.0-or-later
// Whom the player is with, in the game: what the readings of the name on the card (name_match.h) add up to. Pure:
// no Eden, no clock, no drawing. A name read is proof; pointing at someone, a house or the list is not.
#pragma once

#include <cstdint>
#include <optional>

#include "context_nav.h"

namespace tlc::seen {

// One visit: a resident counts once two different copies of the game's picture name them. Then the page of the
// residents is asked for (context_nav.h) at every copy that still names them; the card gone, hidden or unreadable
// says nothing, and the page waits (nav::ShopHold). A name clearly written that is nobody's in the save ends the
// visit: they are with someone else, and a wrong resident is worse than none.
class Visit {
public:
    // What the copy number `sample` says: a slot, or nullopt: no card, or nobody for certain. `stranger`: then, the
    // letters of a card clearly written that name nobody of the save (NameCrop::Ink::hash); 0: not so.
    constexpr void Read(std::uint64_t sample, std::optional<std::uint32_t> slot, std::uint64_t stranger = 0) {
        if (sample < last_)
            return; // an answer that comes after a newer one
        last_ = sample;
        same_ = !stranger_ || stranger_ == stranger;
        stranger_ = slot ? 0 : stranger;
        if (!slot) {
            candidate_.reset();
            now_ = false;
            return;
        }
        if (slot == settled_) {
            candidate_.reset();
            now_ = true;
            return;
        }
        if (candidate_ == slot && first_ != sample) {
            settled_ = slot;
            candidate_.reset();
            now_ = true;
            return;
        }
        if (candidate_ != slot)
            candidate_ = slot, first_ = sample;
        now_ = false; // someone else, perhaps: the sheet stays as it is
    }
    // Another save: the slots may have changed hands.
    constexpr void Forget() {
        settled_.reset();
        candidate_.reset();
        now_ = false;
        stranger_ = 0;
    }
    constexpr bool Doubting() const { return candidate_.has_value(); }
    // `context`: the one under way (nav::ContextNav::Context). A stranger ends a visit as the island does, by the same
    // two readings and the same time, but never anything else; other letters start again.
    constexpr std::optional<nav::Claim> Claim(int context) const {
        if (stranger_ && same_ && context == int(Screen::MiiTouch) + 1)
            return nav::Claim{.sample = last_};
        if (!now_ || !settled_)
            return std::nullopt;
        return nav::Claim{int(Screen::MiiTouch) + 1, nav::Residents, 1, 0, nav::ShopHold, last_, *settled_};
    }

private:
    std::optional<std::uint32_t> settled_, candidate_;
    std::uint64_t first_ = 0, last_ = 0, stranger_ = 0;
    bool now_ = false;  // the last copy named settled_
    bool same_ = true;  // the last copy has the letters of the one before, if that was a stranger's
};

} // namespace tlc::seen
