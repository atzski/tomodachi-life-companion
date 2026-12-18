// SPDX-License-Identifier: GPL-3.0-or-later
// The page "journal": what changed on the island, newest first, day by day. [JOURNAL] owns this pair of files.
// Opened by a round button of the island's page. A touch on a line brings the game to that resident (the player's own
// list of Mii, D37), or shows the building on the map. What is told, and from what: journal.h.
#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "journal.h"
#include "page_kit.h"

namespace tlc {

// Places and sizes: ours, those of package/dualscreen/manifest.json, page "journal".
namespace journal {
inline constexpr int PaperWidth = 1216, PaperHeight = 920;
inline constexpr int RowWidth = 1160, RowHeight = 104; // a day and a line alike
inline constexpr int MaxRows = 500;                    // "journal.t{i}", repeat
inline constexpr int FaceSide = 72, FacePitch = 88, FaceLeft = 60;
inline constexpr int ButtonPitch = 116; // the button takes the place of the builder's when that one is not there
} // namespace journal

class JournalPage final : public ContextPage {
public:
    void Publish(PageTick& tick) override;
    bool Loaded(const PageTick& tick) const override;
    std::vector<std::string> Opening() const override { return opening_; }
    bool Act(PageTick& tick, std::string_view action, std::int64_t argument) override;
    std::optional<Picture> Draw(const PageDraw& draw, const std::string& rest) override;
    void Save(const PageSave& save) override;
    void Work(const std::filesystem::path& folder) override;
    void Give(journal::Facts facts); // what Save read

private:
    struct Row {
        std::string key;        // of its picture
        std::uint32_t event = 0; // Event::number; 0: a day
    };
    std::shared_ptr<const journal::Journal> Current() const;
    void Arrange(const PageTick& tick, const journal::Journal& of);
    Picture DrawLine(const PageDraw& draw, const journal::Journal& of, const journal::Event& event) const;

    mutable std::mutex mutex_;
    std::shared_ptr<const journal::Journal> shown_;    // mutex_: whole, replaced, never changed; it has a `last`
    std::shared_ptr<const journal::Facts> facts_;      // mutex_: of the last save
    std::shared_ptr<const journal::Foods> foods_;      // mutex_: null until the game's tables were read
    std::uint32_t seen_ = 0;                           // mutex_: the newest event the player has had on screen
    std::uint64_t seen_on_ = 0;                        // mutex_: on that island
    bool work_ = false;                                // mutex_

    // Save worker.
    journal::Journal mine_;
    std::shared_ptr<const journal::Facts> taken_;
    bool fed_ = false;
    std::vector<std::uint8_t> written_;

    // Tick thread.
    std::shared_ptr<const journal::Journal> arranged_;
    std::uint64_t arranged_for_ = 0; // language and faces
    std::vector<Row> rows_;          // newest first
    std::vector<std::string> opening_;
    bool was_shown_ = false;
    std::int64_t opened_ = 0, press_at_ = 0;
};

} // namespace tlc
