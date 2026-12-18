// SPDX-License-Identifier: GPL-3.0-or-later
// Which sound of the game answers which action of the companion, and those sounds read from the
// player's own game. The names come from the game's table "button or event -> sound" (SLink2); the
// two that are our choice are marked. No Eden dependency.
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mixer.h"

namespace tlc {
enum class Sound : std::uint8_t {
    Category, // SE_UI_Decide4: a tab, a category, an order, a colour
    Choose,   // SE_UI_Decide5: a row, a tile, a card
    Enter,    // SE_UI_Decide5_s: a big button that leads elsewhere; the padlock shuts
    Card,     // SE_UI_Open: a card opens over the map
    Close,    // SE_UI_Close
    Page,     // SE_UI_PAGE: the arrows
    Tool,     // SE_UI_Decide2: the building tool
    Centre,   // SE_UI_anim_SizeChange_play: another resident takes the middle of the web
    Unlock,   // SE_UI_button_uncheck: the padlock opens
    Refused,  // SE_UI_Down_Short. OURS: the game has no "refused" event, this is its island editor's warning
    Logo,     // SE_UI_Decide5_b. OURS: the button of the title; the game has no sound for its logo
    Count
};
constexpr std::size_t SoundCount = std::size_t(Sound::Count);

// What is not an action of the manifest, for the one who sees it happen.
constexpr Sound LogoSound = Sound::Logo,
                ResidentTouchedSound = Sound::Choose; // a resident walking on the map

// What an action did. Only the one who did it knows: the same name may open, close or do nothing.
enum class Outcome : std::uint8_t {
    Nothing, // the same tab again, the sea, a picture not ready yet: never a sound
    Done,    // it opened, chose or turned something
    Moved,   // rel_tap: another resident takes the middle; map_tap: one who walks there was touched
    Closed,  // rel_tap, sheet_piece, map_tap: what was open went away
    Refused, // the control is on screen and cannot act
};

struct ActionSound {
    std::string_view action;
    std::optional<Sound> done, moved, closed, refused; // nullopt: deliberately silent
};
// Every action of package/dualscreen/manifest.json has its row (tests/test_sound.inc checks it): a new
// action is one more line in the Table of sounds.cpp.
const ActionSound* FindActionSound(std::string_view action); // nullptr: unknown
// Silent for an unknown action.
std::optional<Sound> SoundOf(std::string_view action, Outcome outcome);

// A file of the game by its path in the RomFS, nullopt when it cannot be read (as CatalogReader).
using SoundReader = std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)>;
using SoundLog = std::function<void(const char*)>;

std::string_view SoundName(Sound sound); // the game's own name

// The sounds in memory, about 0.5 MB once all are here. One thread fills it, any other may ask.
class SoundBank {
public:
    static constexpr std::uint32_t Rate = 48000; // of every sound we use; another rate is refused

    // One archive of the game, read, unpacked and thrown away: slow, for a worker. Whether another one
    // remains. What is missing stays silent, with one line in the log.
    bool LoadNext(const SoundReader& read, const SoundLog& log);
    // nullptr until it is read, and for good when the game does not have it. Never waits.
    const Clip* Get(Sound sound) const {
        const auto i = std::size_t(sound);
        return i < SoundCount && ready_[i].load(std::memory_order_acquire) ? &clips_[i] : nullptr;
    }

private:
    std::array<std::vector<std::int16_t>, SoundCount> pcm_;
    std::array<Clip, SoundCount> clips_;
    std::array<std::atomic<bool>, SoundCount> ready_{};
    std::size_t archive_ = 0;
    std::optional<std::string> number_; // of the game's version, once read; empty: unknown
};

// The names the table does not know, each said once (the host's thread only).
class UnknownActions {
public:
    // Whether it is worth a line in the log: unknown, and not said yet.
    bool Say(std::string_view action);

private:
    static constexpr std::size_t Most = 16; // the manifest is ours: more would be a fault, not news
    std::vector<std::string> said_;
};
} // namespace tlc
