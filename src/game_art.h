// SPDX-License-Identifier: GPL-3.0-or-later
// Draws the companion's screens with the masks, the font and the words of the player's own game.
// Positions, sizes and colours are the ones measured in its layouts: docs/DESIGN_SYSTEM.md.
// Everything here is slow (tens of milliseconds): never call it from the tick thread.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game_files.h"
#include "inventory.h"
#include "island.h"
#include "language.h"
#include "profile.h"
#include "relations.h"

namespace tlc {
namespace draw {
struct Colour; // canvas.h
}

// Whole file of the game's RomFS, nullopt when it cannot be read.
using RomReader = std::function<std::optional<ByteVector>(const std::string& path)>;

// The sheet of a resident, at (300, 8) of the canvas, and the foods that take the place of its
// relations (the game's FoodListIn), at (321, 416): package/dualscreen/manifest.json.
inline constexpr int SheetWidth = 924, SheetHeight = 932;
inline constexpr int TastesWidth = 550, TastesHeight = 495;
// Size food icons are drawn at: P_FoodIcon_00 (53 x 0.98 x 1.05).
inline constexpr int FoodIconSide = 55;

// --- B1 : tenue en icônes (fiche d'un habitant) ---
// The outfit's card in the sheet (sheet coordinates; on the canvas add (300, 8)). The layout of
// its icons is ours: at most 4 in one centred row, 10 px apart, as large as the card lets them be
// up to 88 px; 5 or 6 in two centred rows of 3 at most, 52 px. Pieces past the 6th are not drawn.
inline constexpr int OutfitLeft = 607, OutfitTop = 446, OutfitWidth = 299, OutfitHeight = 124;
inline constexpr std::size_t OutfitIconMax = 6;
inline constexpr int OutfitIconMaxSide = 88, OutfitIconGap = 10, OutfitTwoRowsSide = 52;
struct IconRect {
    int x = 0, y = 0, side = 0; // side 0: not drawn
};
// Where the i-th of n pieces is drawn (n counts at most OutfitIconMax); shared by the drawing and
// the tap on a piece.
// `large` [SEEN]: the card of a sheet the game opened, OutfitLargeHeight high: two columns, at most three rows; one
// piece alone, a whole outfit most of the time, takes the place of four.
inline constexpr int OutfitLargeHeight = 350, OutfitLargeSide = 136, OutfitLargeGap = 14;
constexpr IconRect OutfitIconRect(std::size_t n, std::size_t i, bool large = false) {
    n = n < OutfitIconMax ? n : OutfitIconMax;
    if (i >= n)
        return {};
    if (large) {
        const int rows = int(n + 1) / 2, side = n == 1      ? 2 * OutfitLargeSide + OutfitLargeGap
                                                : rows <= 2 ? OutfitLargeSide
                                                            : (OutfitLargeHeight - 4 * OutfitLargeGap) / 3;
        const int row = int(i / 2), in_row = row < int(n / 2) ? 2 : 1;
        const int x0 = OutfitLeft + (OutfitWidth - in_row * side - (in_row - 1) * OutfitLargeGap) / 2;
        const int y0 = OutfitTop + (OutfitLargeHeight - rows * side - (rows - 1) * OutfitLargeGap) / 2;
        return {x0 + int(i % 2) * (side + OutfitLargeGap), y0 + row * (side + OutfitLargeGap), side};
    }
    if (n <= 4) {
        const int count = int(n), gaps = OutfitIconGap * (count - 1);
        const int fit = (OutfitWidth - gaps) / count;
        const int side = fit < OutfitIconMaxSide ? fit : OutfitIconMaxSide;
        const int x0 = OutfitLeft + (OutfitWidth - (count * side + gaps)) / 2;
        return {x0 + int(i) * (side + OutfitIconGap), OutfitTop + (OutfitHeight - side) / 2, side};
    }
    constexpr int side = OutfitTwoRowsSide, pitch = side + OutfitIconGap;
    const int row = int(i / 3), in_row = row == 0 ? 3 : int(n) - 3, column = int(i % 3);
    const int x0 = OutfitLeft + (OutfitWidth - (in_row * side + OutfitIconGap * (in_row - 1))) / 2;
    const int y0 = OutfitTop + (OutfitHeight - (2 * side + OutfitIconGap)) / 2;
    return {x0 + column * pitch, y0 + row * pitch, side};
}
// --- fin B1 ---
// --- B2 : nom d'une pièce de tenue au toucher ---
// The zone that takes the taps on the outfit (manifest.json, piece.tap: canvas (897, 454), 319 x 124,
// sheet (597, 446)) and the balloon over the card (manifest.json, piece: canvas (897, 378), 319 x 76).
inline constexpr int PieceZoneLeft = OutfitLeft - 10, PieceZoneTop = OutfitTop;
inline constexpr int PieceBubbleWidth = 319, PieceBubbleHeight = 76;
// The piece of n (as OutfitIconRect) under (x, y) of the sheet: its icon or the half gap around it
// (ours, for a finger); SIZE_MAX elsewhere.
constexpr std::size_t OutfitPieceAt(std::size_t n, int x, int y, bool large = false) {
    constexpr int Slop = OutfitIconGap / 2;
    for (std::size_t i = 0; i < n && i < OutfitIconMax; ++i) {
        const auto at = OutfitIconRect(n, i, large);
        if (x >= at.x - Slop && x < at.x + at.side + Slop && y >= at.y - Slop && y < at.y + at.side + Slop)
            return i;
    }
    return SIZE_MAX;
}
// --- fin B2 ---
// An icon of the game at the size it is drawn, null when it cannot be had.
using IconSource = std::function<std::shared_ptr<const Picture>(const std::string& path, int side)>;

inline constexpr int WaveFrames = 1000; // length of the game's loop
inline constexpr int WaveStep = 2;      // frames between two entries of the table
inline constexpr int WaveColumns = 310; // 4 px each, 1240 px in all
inline constexpr int WaveSlopes = 9, WaveParts = 4; // -4..4 px per column; quarters of a pixel
inline constexpr int WaveEdges = WaveSlopes * WaveParts;
inline constexpr int WaveTop = 780;     // canvas row of the top of WavePicture()
inline constexpr int ButtonFrames = 18; // "Decide"
inline constexpr int TabWidth = 208, TabHeight = 120;       // Button_CategoryText_00 at 0.9
// The island's page (manifest.json, page "ile"): the frame at (12, 8) holds the title at (20, 16)
// and the map at (20, 102). A row of the list of residents, at (16, 132), every 88 px. Ours.
inline constexpr int MapFrameWidth = 1216, MapFrameHeight = 920;
inline constexpr int TitleWidth = 1200, TitleHeight = 72;
inline constexpr int ListRowWidth = 276, ListRowHeight = 80;

// The island's title as the game writes it (Menu_IslandInfo_00/IslandName, "île <name>"), with its
// first letter in capitals as the game does at the head of a line: "Île <name>".
std::string IslandTitleText(const Messages& words, const std::string& name);

// The page of things (manifest.json, page "objets"): the row of categories at (340, 14), the
// paper at (24, 132), and one picture per thing, 5 a row, in the scroll region at (40, 194).
inline constexpr int ShelfIconWidth = 108, ShelfIconHeight = 116;
inline constexpr int ItemsPaperWidth = 1192, ItemsPaperHeight = 808;
inline constexpr int ItemTileWidth = 232, ItemTileHeight = 246, ItemIconSide = 184;
// --- D1 : fiche d'un objet (page Objets) ---
// The card of one thing, after Menu_ItemBookInfo_00, at (40, 200) of the page; its icon window.
inline constexpr int ItemCardWidth = 1160, ItemCardHeight = 560, ItemCardIconSide = 300;
// --- fin D1 ---
// --- D2 : tri et flèches de la fiche d'objet ---
// The order's button on the paper's top right (manifest.json, "inv.sort": 360 x 56 at (836, 136)),
// and the card's arrows (manifest.json, "card.left" / "card.right": 110 x 140). Sizes ours.
inline constexpr int SortButtonWidth = 360, SortButtonHeight = 56;
inline constexpr int PageArrowWidth = 110, PageArrowHeight = 140;
// --- fin D2 ---
// --- E : fiche d'un bâtiment (page Île) ---
// The card of an object placed on the island, at (40, 200) of the page (manifest.json, "place.card"):
// the size and the icon of the card of a thing.
inline constexpr int PlaceCardWidth = ItemCardWidth, PlaceCardHeight = ItemCardHeight;
// --- fin E ---
// [WALK] The card of a resident touched on the map (manifest.json, "mii.card").
inline constexpr int MiiCardWidth = 590, MiiCardHeight = 340;

struct WavePoint {
    std::int16_t y;    // canvas row of the edge at the middle of the column
    std::uint8_t edge; // which WaveEdge() picture draws it
};

class GameArt {
public:
    struct Canvas; // canvas.h: the drawing toolkit, for the pages that have their own files

    // Null when a file cannot be used; `missing` then says which.
    // `lang`: the language of its fonts and of the companion's own words on every picture below.
    static std::shared_ptr<const GameArt> Load(const RomReader& read, std::string* missing = nullptr, Lang lang = DefaultLang);
    ~GameArt();
    // The one it speaks: English (DefaultLang) when the fonts of the one asked for could not be read. The words of the
    // game and the catalogue shown with it must be in that one.
    Lang Language() const { return lang_; }
    // The same in another language: the fonts only are read, when they are others. Null when they cannot be.
    std::shared_ptr<const GameArt> In(const RomReader& read, Lang lang) const;
    // How many letters of `text` these fonts do not have (drawn "?").
    std::size_t Missing(const std::string& text) const;

    // Words of the game in one language; empty when the game has none.
    static Messages LoadWords(const RomReader& read, const std::string& language, std::string* from = nullptr);

    // `portrait` is a picture of FindPortraits(), null when it has not been seen yet. `can_see`:
    // the host lets us look at the game's list, so the sheet may tell the player to open it.
    // `visit` [SEEN]: the game shows this resident's own card at the same time: neither their type, happiness, stomach,
    // favourites nor first CardBonds ties, which it has, but their home (Home: alone, with a map VisitMapTall high;
    // Bonds: VisitMapHeight, over the place of the other ties) and what they wear, larger. Layout: ours.
    enum class Visit : std::uint8_t { None, Bonds, Home };
    static constexpr std::size_t CardBonds = 3;
    static constexpr int VisitMapWidth = 530, VisitMapHeight = 335, VisitMapTall = 697; // at (31, 196) of the sheet
    Picture Sheet(const Resident& r, const Picture* portrait, bool can_see, const Messages& words, const SheetFacts& facts,
                  const IconSource& icons, Visit visit = Visit::None) const; // SheetWidth x SheetHeight
    // [WALK] The top of that sheet alone, over the island's map: personality, name, happiness, stomach, and room
    // for a button below (its height is ours).
    Picture MiiCard(const Resident& r, const Messages& words, const SheetFacts& facts) const; // MiiCardWidth x Height
    // B2: the name of one piece of the outfit in the game's balloon (RankTextBase, as on the cards of
    // the relations); nullopt: Word::NameUnavailable. PieceBubbleWidth x PieceBubbleHeight.
    Picture PieceBubble(const std::optional<std::string>& name) const;
    // "Préférés" and "Détesté / Super détesté", in the frame of the relations.
    Picture Tastes(const SheetFacts& facts, const IconSource& icons, const Messages& words) const; // TastesWidth x Height
    // The title of the ties on a sheet opened by hand: apart, it goes with them when the foods take their place.
    static constexpr int TiesTitleWidth = 270, TiesTitleHeight = 48;
    Picture TiesTitle() const;
    Picture BondCard(const Bond& b, const Resident* other, const Picture* portrait,
                     const Messages& words) const;                                                        // 530 x BondCardHeight
    // The game's is 150 high, three of them in a card 40 px higher than ours: a little closer, three show whole.
    static constexpr int BondCardHeight = 136;
    Picture Row(const Resident& r, const Picture* portrait, bool selected, const Messages& words) const;  // ListRowWidth x Height
    Picture Heading(const Island& island) const;                                         // 276 x 104
    // "Île <name>" on the left, the money on the right; the money alone when the name is unknown.
    Picture IslandTitle(const Island& island, const Messages& words) const;              // TitleWidth x Height
    Picture MapFrame() const;                                                            // MapFrameWidth x Height
    // `back`: the game's arrow of the way back before the word.
    Picture Button(const std::string& text, std::optional<int> frame, bool back = false) const; // 344 x 112
    Picture WavePicture() const;                                                         // 1240 x 300
    // One of the tabs. TabWidth x TabHeight. [DEBUT] `icon` (tab_icons.h), as large as the tab; without it, its words at
    // the size at which all of them fit.
    Picture Tab(std::span<const std::string> labels, std::size_t which, bool chosen, const Picture* icon = nullptr) const;
    // The page of things; nullopt when the game's files for it could not be read.
    std::optional<Picture> ShelfIcon(std::size_t shelf, bool chosen) const;              // ShelfIconWidth x Height
    std::optional<Picture> ItemsPaper(ItemsShelf shelf, const std::string& title,
                                      const std::string& message) const;                 // ItemsPaperWidth x Height
    std::optional<Picture> ItemTile(const OwnedItem& item, const IconSource& icons) const; // ItemTileWidth x Height
    // --- D1 : fiche d'un objet ---
    // Icon, name, count (none when 0), price (ShownPrice) and description (ShownCaption), never the
    // Encyclopaedia's number.
    // Without its paper (CardFrame): what slides to the next thing.
    // `fans`: faces of residents who like it, already allowed to be seen (null: not seen yet), may be empty.
    std::optional<Picture> ItemCard(const OwnedItem& item, const IconSource& icons,
                                    const std::vector<const Picture*>& fans) const; // ItemCardWidth x Height
    Picture CardFrame() const; // ItemCardWidth x Height: the card, the icon's window, the line of the name
    // Menu_ItemBookInfo_00/P_Window_01, the veil behind a card: black; its opacity (motion::Veil) is the widget's.
    static Picture Veil();
    // --- fin D1 ---
    // --- D2 : tri et flèches de la fiche d'objet ---
    // The order's word of LayoutMsg/Common_Footer_00 (SortLabel; "ResidentList_ManualSort" for the
    // save's own order) in a pill; nullopt when the game has no such word.
    std::optional<Picture> SortButton(ItemsSort sort, const Messages& words) const; // SortButtonWidth x Height
    // Common_ArrowPage_00 (P_Arrow_00, ArrowPage^s), pointing right, or mirrored to the left;
    // nullopt when that file could not be read.
    std::optional<Picture> PageArrow(bool right) const; // PageArrowWidth x Height
    // "Show it on the map": the island editor's own sign for its view from above (Island_Edit_01,
    // IconIslandToolBirdView), on the button of the categories; nullopt when the game has not got it.
    std::optional<Picture> LocateButton() const; // ShelfIconWidth x Height
    // --- fin D2 ---
    // --- E : fiche d'un bâtiment ---
    // Icon, name and description of an object on the island (tlc::PlaceOf), as ItemCard draws them;
    // no count, no price. `icon`: "Icon/....bntx.zs", "" when there is none.
    Picture PlaceCard(const std::optional<std::string>& name, const std::optional<std::string>& caption,
                      const std::string& icon, const IconSource& icons) const; // PlaceCardWidth x Height
    // --- fin E ---
    // The page of relations: its card and blue field, the same for everyone; over it, on nothing,
    // `centre` (index of a resident) in the middle of the people they have a tie with
    // (LayOutRelations); the key of the colours, when that layout has no word under the names; and the
    // card of the tie between two residents. `faces`: one per resident, null when not seen yet.
    Picture RelationsField() const;                                                      // RelationsWidth x Height
    Picture Relations(const Island& island, std::size_t centre, const std::vector<const Picture*>& faces,
                      const Messages& words) const;                                      // RelationsWidth x Height
    Picture RelationPair(const Resident& a, const Resident& b, const Picture* face_a, const Picture* face_b,
                         const Messages& words) const;                                   // PairWidth x PairHeight
    Picture RelationKey(const Island& island, std::size_t centre, const Messages& words) const; // RelationKeyWidth x Height
    // One face of that page, alone, for what moves over it: its ring is the colour of a tie (an index
    // of Relation), white (RingWhite) or the orange of the choice (RingSelected); with the badge of a
    // fight, its top at `badge` from the centre.
    static constexpr std::size_t RingWhite = SIZE_MAX, RingSelected = SIZE_MAX - 1;
    Picture FacePicture(const Picture* portrait, std::size_t ring, float diameter,
                        std::optional<float> badge = std::nullopt,                       // RelationFaceSide, square
                        std::optional<float> cloud = std::nullopt, const Messages* words = nullptr) const; // RelationCloudOf, from the centre

    // [SEEN] The game's thought bubble over a resident who has something to say (Layout/Balloon_Icon_00), in the
    // middle of a square of `side` pixels, MarkBlob of it wide; `drawing`, one after the other, of thoughts::Drawings. `kind`: its colour only, as
    // RSDB/TroubleParam.BalloonType names it; Unknown when that cannot be read. nullopt: it could not be drawn.
    enum class MarkerKind : std::uint8_t { Unknown, Normal, Relation, Depress, Love, Fight };
    std::optional<Picture> Marker(MarkerKind kind, int drawing, int side) const;
    static constexpr float MarkBlob = 128 / 160.f; // the rest is for its shadow and its dots (ours)

    // --- 0.8.0: what the pages share ---
    // The way back to the tabs, on the button of the categories; nullopt when the game has not got the icon
    // (Common_FooterKey_00, IconFooterBack^s).
    // The paper around a corner of the map, round (ours): 0 and 1 above, 2 and 3 below, left then right.
    static constexpr int MapCornerSide = 40;
    static Picture MapCorner(int which);
    std::optional<Picture> BackButton() const;                    // ShelfIconWidth x Height
    // A coloured icon (square, at most 84 x 0.9 px) on the button of the categories: the way to the
    // building page on the map.
    std::optional<Picture> IconButton(const Picture& icon, bool white = false) const; // white: on a card's cream, as its other buttons // ShelfIconWidth x Height
    // Masks already loaded, for canvas.h. DropBase only when HasItems().
    const Mask& CardCorner() const { return card_corner_; } // ProfCardCorner^s
    const Mask& PillCorner() const { return pill_; }        // CharacterBg^s
    const Mask& SmallCorner() const { return icon_corner_; } // CornerS^s
    const Mask& MiddleCorner() const { return corner_; }    // CornerM^s
    const Mask& LineMask() const { return line_; }          // Line^s
    const Mask& PatternMask() const { return pattern_; }    // CmnFacePartsBG_00^r, 768 x 768
    const Mask& DropBase() const { return drop_; }          // DropBtn_00^s
    bool HasItems() const { return items_ok_; }
    Picture RoundButton(const Mask& icon, bool chosen) const; // Button_CategoryIcon_00
    // The game's stomach, centred on (x, y): 94 pixels wide times `scale`.
    void Stomach(Canvas& c, float x, float y, std::int32_t fullness, float scale = 1) const;

    // What hides the wave above its edge, one column wide: 4 x 80, the edge at row 72.
    static Picture WaveEdge(int index);

    // The wave's edge for each column, every WaveStep frames of the loop.
    const std::vector<WavePoint>& WaveTable() const { return wave_; }
    std::size_t Bytes() const { return bytes_; } // held: masks, fonts, the wave

private:
    struct Font;
    GameArt();
    GameArt(const GameArt&);
    bool LoadFonts(const RomReader& read, std::string* missing);
    const Font* Face(std::uint32_t code_point, int& glyph) const;
    std::vector<WavePoint> TraceWave(const Mask& wave, const Mask& bend) const;
    void SheetTop(Canvas& c, const Resident& r, const Messages& words, const SheetFacts& facts, float CardHeight, bool own) const;
    void Food(Canvas& c, float x, float y, const FoodLine& line, const IconSource& icons, const Messages& words) const;
    void SwitchButton(Canvas& c, float x, float y, const Messages& words) const;
    void SheetOwn(Canvas& c, const Resident& r, const Messages& words, const SheetFacts& facts, const IconSource& icons) const;
    void SheetVisit(Canvas& c, const Resident& r, Visit visit) const;
    // The pink cloud of a secret love, as the game's (W_LoveBase_00): its body `height` high, its top at `y`.
    void Cloud(Canvas& c, float x, float y, float height, const Messages& words) const;
    // An arrow of the game (RelationArrow_00), its shaft as long as it takes.
    void Arrow(Canvas& c, float x, float y, float wide, float k, bool left, const draw::Colour& colour) const;
    // A face in a ring (as FacePicture); a link in the colour of a tie; the badge of a fight.
    void Face(Canvas& c, float x, float y, float diameter, const Picture* portrait, std::size_t tie) const;
    void Link(Canvas& c, float x0, float y0, float x1, float y1, const draw::Colour& colour, float scale,
              bool point0 = false, bool point1 = false) const;
    void Badge(Canvas& c, float x, float y, float scale) const;

    std::vector<std::shared_ptr<const Font>> fonts_; // digits first, then letters; shared by the languages that write with them
    Mask pattern_, card_corner_, card_wave_, pill_, corner_, ranking_, silhouette_, dot_, line_;
    Mask food_row_, icon_corner_, stomach_back_, stomach_, stomach_inside_;
    Mask gauge_, gauge_base_, bubble_left_, bubble_right_, badge_;
    Mask button_, button_pressed_, button_bend_, rough_, tab_;
    // The page of things (Menu_Item_00 and its parts); items_ok_ when all of them were read.
    std::array<Mask, ItemsShelfCount> shelf_icons_;
    std::array<Mask, 5> papers_; // MiiPresentBG_Food, _Clothes, _Goods, _IslandEdit, _House
    Mask drop_, have_, new_dot_, new_shadow_;
    bool items_ok_ = false;
    // --- D2 : la flèche de Common_ArrowPage_00, si elle a pu être lue ---
    Mask page_arrow_;
    bool page_arrow_ok_ = false;
    Mask bird_view_;
    bool bird_view_ok_ = false;
    // --- fin D2 ---
    Mask back_; // 0.8.0
    bool back_ok_ = false;
    std::array<Mask, 5> thought_, scribble_; // [SEEN] MiiTouchBalloon_0n^s; IconTrouble_0n^s, the first four
    Mask thought_dot_;                       // MiiTouchBalloonS_00^s
    bool thoughts_ok_ = false;
    // The page of relations: a link (RelationMulti_L, BC5), its point (RelationMulti_Arrow00) and an arrow (RelationArrow_00, BC5).
    Mask link_, link_point_, arrow_;
    std::array<Mask, 4> cloud_; // left, middle, its tail, right
    bool relations_ok_ = false;
    Lang lang_ = DefaultLang;
    std::vector<WavePoint> wave_;
    std::size_t bytes_ = 0;
};

} // namespace tlc
