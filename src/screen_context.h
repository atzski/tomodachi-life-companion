// SPDX-License-Identifier: GPL-3.0-or-later
// Which screen of the game a copy of its picture shows. Pure: some hundreds of pixels are read, nothing
// is kept; on the tick thread (5 us on a PC). No dependency on Eden.
//
// Where the signs come from (docs/REVERSE_ENGINEERING.md, "Reconnaitre l'ecran du jeu"): the layouts of
// the game, 1920 x 1080, colours of their materials encoded to sRGB. SEEN in real captures: the island, the
// X menu, the list of residents, the yellow wipe; the food, clothes, interior and building shops; the food
// and building splashes; building (its root, its drawer of elements, also as a page, an object in hand, the
// dropper); a resident faced (three rooms, outside); the first page of the encyclopedia.
// PREDICTED from the files: the goods and buy-back shops, the other splashes, building's ground tools, the
// workshop, the other drawers. Building's camera view hides its key after a while and is then Unknown. All
// colours, places and tolerances are in one table at the top of screen_context.cpp. They are sRGB, what the
// host gives; a screenshot by adb is in the panel's Display P3 and must be converted first.
#pragma once

#include <cstdint>

namespace tlc {

inline constexpr int ScreenWidth = 1920, ScreenHeight = 1080;

enum class Screen : std::uint8_t {
    Unknown,      // nothing recognised, a fade, a dialogue, a half-drawn frame: never "it is over"
    Wipe,         // plain yellow: the game is changing screens
    Island,       // its HUD over the island (Island_Main_00)
    XMenu,        // Island_Menu_00
    Residents,    // Menu_ResidentList_00
    YellowMenu,   // another menu on the same yellow
    Building,     // Island_Edit_01: its camera key or its "end" button; its drawer of elements (Menu_Item_00)
    NameBar,      // a name bar without building's keys: the house's changes have one too
    ShopFood,     // Menu_ShopFood_00... : the shop's band, paper and wallet
    ShopClothes,
    ShopInterior,
    ShopGoods,
    ShopBuilding,
    ShopTreasure, // the buy-back shop
    ShopPaper,    // a shop's band and paper without its wallet: a gift, a screen sliding in
    Splash,       // Menu_ShopFade_00, on the way into a place (Seen::splash)
    Workshop,     // the cream paper of the workshop, which the Mii editor has too
    MiiTouch,     // facing a resident: the two discs at the bottom right, with or without a speech bubble
    Drawer,       // a cream drawer over the scene: foods, gifts, houses
    Encyclopedia, // its categories; what is behind them was never captured
    News,         // [NEWS] the desk of the news' studio, or the strip with their logo over a report
    MiiList,      // Menu_MiiList_00, the list of the button Y: a Drawer where a resident's name is read (mii_list.h)
    Drawing,      // [DESSIN] the workshop's drawing screen, by its bar of tools (draw_sight.h). Never captured
    // Read in island_gestures.h, only while a plan waits for them; nobody else ever gets them.
    OnMii,        // Island, the hand on a resident: "(hold) A: grab"
    Carrying,     // a resident hangs from the hand
    MenuLine,     // XMenu, the hand on the line wanted, one of four that only open a screen
    GiftDisc,     // facing a resident, after X: the hand on the disc wanted
    DrawAimed,    // [DESSIN] Drawing, the highlight just brought by our cross to what was wanted (draw_page.h)
    MiiEditor,    // [MII] the editor of a Mii: its column of parts, or the settings of its personality (mii_sight.h). Filmed
    Count
};
// The frames of Menu_ShopFade_00_TypeShop.
enum class Splash : std::uint8_t { Food, Clothes, Building, Interior, Treasure, Goods, PhotoStudio, Workshop, None };

struct Seen {
    Screen screen = Screen::Unknown;
    Splash splash = Splash::None; // Screen::Splash only
    bool operator==(const Seen&) const = default;
};

// RGBA8, sRGB, rows top down: the whole picture (step 1) or every second pixel of every second row
// (step 2: 960 x 540, the witness's frames). Only even pixels are read, so both say the same.
struct ScreenView {
    const std::uint8_t* rgba = nullptr;
    int step = 1;
};
Seen ScreenOf(const ScreenView& view);
// On a picture of Screen::Island: its footer says "leave the house", so the scene is a room, not the island.
bool InHouse(const ScreenView& view);

constexpr bool IsShop(Screen s) {
    return s >= Screen::ShopFood && s <= Screen::ShopTreasure;
}
// The game shows itself, a menu to look at, or nothing but its way to another screen: the player can have got,
// used or built nothing there. Every other screen is one where something may have changed, Unknown included.
// YellowMenu is not one of them: which menu it is cannot be told.
constexpr bool NothingDone(Screen s) {
    return s == Screen::Island || s == Screen::XMenu || s == Screen::Residents || s == Screen::Wipe || s == Screen::Splash;
}
// [DEBUT] The game is being played: signs of their own, none of which the start has (the first pictures are yellow, with a
// tip; the title is the island without its HUD, under the balloon of the logo, in a circle that opens). Left out: what
// has one sign only, or is yellow and unnamed. Captures of the start: all Unknown, Wipe or YellowMenu.
constexpr bool IsPlay(Screen s) {
    switch (s) {
    case Screen::Island: case Screen::XMenu: case Screen::Residents: case Screen::Building: case Screen::Workshop:
    case Screen::MiiEditor: case Screen::MiiTouch: case Screen::Encyclopedia: case Screen::News: case Screen::MiiList:
        return true;
    default:
        return IsShop(s);
    }
}
// For the log and the witness's files: a word without spaces.
const char* ScreenName(Screen s);

} // namespace tlc
