// SPDX-License-Identifier: GPL-3.0-or-later
// The way into a place and out of it. The game closes a curtain in the colour of the place (Screen::Splash, whose frame
// names it) 0.6 to 1.3 s before the shop, or the island, can be read behind it (Thor, 16 December: S/try1 to try3).
// So the splash is enough to close ours and to turn the page behind it; it only opens on what the game shows then.
// Two splashes of one place look the same: it is the way out only when that shop has been read since the way in.
// Pure: no Eden, no clock.
#pragma once

#include <optional>

#include "context_nav.h"

namespace tlc::nav {

class Doorway {
public:
    // Ours: the longest measured is 1.3 s. Past it, what was believed is taken back.
    static constexpr Us Most = 3000 * Ms;

    // The shop a splash leads to. Unknown: the companion has no page for it, and does nothing.
    static constexpr Screen ShopOf(Splash s) {
        return s == Splash::Food       ? Screen::ShopFood
               : s == Splash::Clothes  ? Screen::ShopClothes
               : s == Splash::Building ? Screen::ShopBuilding
               : s == Splash::Interior ? Screen::ShopInterior
                                       : Screen::Unknown;
    }

    // Each reading. `claim`: what it says by itself; `there`: what the shop of the splash says (ClaimOf), if its page
    // helps. Returns the claim to follow.
    constexpr std::optional<Claim> Read(Us now, const Seen& seen, const std::optional<Claim>& claim, const std::optional<Claim>& there) {
        const auto shop = seen.screen == Screen::Splash ? ShopOf(seen.splash) : Screen::Unknown;
        if (seen.screen == Screen::Splash) {
            if (way_ == Way::Refused || shop == Screen::Unknown || !there || there->page == NoPage)
                return claim;
            if ((way_ == Way::Inside || way_ == Way::Leaving) && shop == shop_) {
                if (way_ == Way::Inside)
                    way_ = Way::Leaving, since_ = now;
                return Out(there->sample);
            }
            if (way_ != Way::Entering || shop != shop_)
                way_ = Way::Entering, shop_ = shop, since_ = now;
            return there;
        }
        if (IsShop(seen.screen)) {
            way_ = Way::Inside, shop_ = seen.screen;
            return claim;
        }
        if (!claim) // a fade, a dialogue, a gift...
            return claim;
        const bool sure = !claim->kind && (way_ == Way::Entering || way_ == Way::Leaving);
        if (way_ != Way::Inside || !claim->kind) // the shop where one builds shows the builder's screens too
            way_ = Way::Nowhere;
        return sure ? Out(claim->sample) : claim;
    }
    // Each tick. True once, when what was expected has not come: nothing is under way any more.
    constexpr bool Late(Us now) {
        if ((way_ != Way::Entering && way_ != Way::Leaving) || now - since_ < Most)
            return false;
        way_ = Way::Refused;
        return true;
    }
    constexpr void Forget() { way_ = Way::Nowhere; }

    constexpr bool Entering() const { return way_ == Way::Entering; }
    // The game's curtain is shut: ours stays so.
    constexpr bool Shut() const { return way_ == Way::Entering || way_ == Way::Leaving; }
    static constexpr Claim Out(std::uint64_t sample) {
        Claim out;
        out.sample = sample, out.sure = true;
        return out;
    }

private:
    enum class Way : std::uint8_t { Nowhere, Entering, Inside, Leaving, Refused };
    Way way_ = Way::Nowhere;
    Screen shop_ = Screen::Unknown; // Entering, Inside, Leaving
    Us since_ = 0;
};

} // namespace tlc::nav
