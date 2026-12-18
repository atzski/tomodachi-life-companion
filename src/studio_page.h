// SPDX-License-Identifier: GPL-3.0-or-later
// The page "atelier": the player's creations. [STUDIO] owns this pair of files.
// Two sheets on one page: the gallery, with the card of one creation over it, and the model, a drawing at
// the size of the workshop's canvas beside its colours. Opened by hand only: nothing on the game's picture
// tells the workshop from the Mii editor, which has the same paper (docs/KNOWN_ISSUES.md).
#pragma once

#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "creations.h"
#include "page_kit.h"

namespace tlc {

// Everything that can be put right on the console without looking for it: places on the 1240 x 1080 page
// and sizes (the colours are at the top of studio_page.cpp). "Game" names the pane it comes from; the rest
// is ours. The places are those of package/dualscreen/manifest.json, page "atelier".
namespace studio {
inline constexpr int TileWidth = 232, TileHeight = 246, MaxTiles = 500; // Objets: 5 a row
inline constexpr int TabPitch = 120, TabSide = 108;                     // Objets: the row of categories
// Game: UGCEditor_DrawSpace_00, P_Frame 808 around P_Transparent 768: 3 pixels for each of the drawing's 256.
inline constexpr int CanvasSide = 768, FrameSide = 808;
inline constexpr int Grids = 4; // none, halves, quarters, sixteenths: UGC.Editor.Setting.Grid
inline constexpr int GridButtonWidth = 84, GridButtonHeight = 90;
inline constexpr int BlobWidth = 110, BlobHeight = 100; // Game: Button_UEColor_01, 110 x 94 and its shadow
inline constexpr std::size_t Blobs = 9;
// Game: UGCEditor_DlgColor_00, P_GradationBk_00 860 x 454 and P_Gradation_00 720 x 42, brought to 330 wide.
inline constexpr int PickerWidth = 330, PickerHeight = 174, HueWidth = 276, HueHeight = 16, CursorSide = 32;
} // namespace studio

class StudioPage final : public ContextPage {
public:
    void Publish(PageTick& tick) override;
    bool Loaded(const PageTick& tick) const override;
    std::vector<std::string> Opening() const override { return opening_; }
    bool Act(PageTick& tick, std::string_view action, std::int64_t argument) override;
    std::optional<Picture> Draw(const PageDraw& draw, const std::string& rest) override;
    void Save(const PageSave& save) override;

private:
    // What the save says, whole: replaced, never changed.
    struct Shelf {
        std::shared_ptr<const CreationList> list; // null: this save has no such tables
        bool entered = false;                     // the player has been in the workshop (Unlock.EnterAtelierCount)
        std::vector<int> tabs;                    // -1, all of them, then the kinds that hold something
    };
    // What drawing a model taught about it (asset worker), by Creation::look.
    struct Model {
        std::vector<DrawnColour> colours;
        bool guide = false;
    };
    struct Slide { // the card's contents, towards the creation beside it
        int way;
        std::uint32_t to;
        std::int64_t out_at, in_at;
    };

    std::shared_ptr<const Shelf> Current() const;
    static const Creation* Of(const Shelf& s, std::uint32_t look);
    void Filter(const Shelf& s);
    static std::string CardKey(const PageTick& t, const Creation& c);
    std::size_t IndexOf(std::uint32_t look) const;
    void PublishGallery(PageTick& t, const Shelf& s);
    void PublishCard(PageTick& t, const Shelf& s);
    void PublishModel(PageTick& t, const Shelf& s);

    static Picture DrawTile(const PageDraw& d, const Creation& made);
    static Picture DrawCard(const PageDraw& d, const Creation& made);
    Picture DrawCanvas(const PageDraw& d, const Creation& made);
    static Picture DrawGuide(const PageDraw& d, const Creation& made);

    mutable std::mutex mutex_;
    std::shared_ptr<const Shelf> shelf_;    // mutex_
    std::map<std::uint32_t, Model> models_; // mutex_

    // Tick thread.
    std::shared_ptr<const Shelf> shown_of_; // the save `tiles_` was made for
    std::vector<const Creation*> tiles_;    // of the tab shown, newest first; into shown_of_
    std::vector<std::string> opening_;      // what the gallery opens with, at the last tick (Loaded)
    int tab_ = -1, tab_next_ = -1;          // a kind, or -1
    std::int64_t tiles_out_ = 0, tiles_in_ = 0, press_at_ = 0;
    motion::Card card_, gallery_{motion::Card::Open}, model_;
    std::uint32_t card_want_ = 0, card_of_ = 0; // Creation::look
    std::optional<Slide> slide_;
    std::uint32_t model_want_ = 0, model_of_ = 0;
    std::size_t cell_next_ = 0;
    int grid_ = 0;
    std::array<motion::Card, studio::Grids - 1> grids_;
    bool folds_ = true;
    motion::Card folds_card_{motion::Card::Open};
    std::size_t colour_ = 0;
    std::int64_t glide_at_ = 0, blob_at_ = 0;
    PickerPlace glide_from_{};
};

} // namespace tlc
