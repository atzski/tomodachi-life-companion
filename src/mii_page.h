// SPDX-License-Identifier: GPL-3.0-or-later
// The page "mii": while the player makes or changes a Mii above, what helps to keep track of it, and nothing to touch
// (DECISIONS.md, D45). It opens by itself on the game's editor (mii_sight.h). No key of the game is pressed from here.
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "live_data.h"
#include "mii_sight.h"
#include "page_kit.h"

namespace tlc {

class MiiPage final : public ContextPage {
public:
    bool Loaded(const PageTick&) const override { return loaded_; }
    std::vector<std::string> Opening() const override { return opening_; }
    void Publish(PageTick& tick) override;
    void Look(const std::uint8_t* frame, std::uint64_t sample, std::int64_t asked_at) override;
    std::optional<Picture> Draw(const PageDraw& page, const std::string& rest) override;
    void Save(const PageSave& save) override;
    bool Watching() const { return looking_; }
    // Save worker: the Mii in the game's editor; nullopt: not read.
    void Live(const std::optional<live::Editing>& now);

    static constexpr int SideWidth = 1060, SideHeight = 680; // "editor.side" of the manifest
    static constexpr int StepsWidth = 1060, StepsHeight = 84;  // "editor.steps"

    const mii::Sight& Seen() const { return sight_; } // for the tests

private:
    struct Person {
        std::uint32_t slot;
        std::uint8_t type;
    };

    // Tick thread only.
    mii::Sight sight_, last_;         // of the last picture; of the last one that showed the editor
    std::optional<std::size_t> part_; // the one that is open, kept while the palette covers it
    bool looking_ = false;
    std::string shown_side_, shown_steps_;
    std::vector<std::string> opening_;
    bool loaded_ = false;

    // Shared with the asset worker and the save worker.
    std::mutex mutex_;
    std::vector<Person> people_;

    std::optional<live::Face> first_, face_; // as the editor opened, and now

    // Asset worker only.
    std::vector<Mask> icons_, plate_, arrows_;
};

// The five settings of a part, in the order of the game's buttons (mii::PadRows), as steps since the editor was opened:
// up, apart, turned, bigger, taller. nullopt: that part has no such setting; all of them: it has none.
using Steps = std::array<std::optional<int>, mii::PadRows>;
Steps StepsOf(mii::Part part, const live::Face& first, const live::Face& now);

} // namespace tlc
