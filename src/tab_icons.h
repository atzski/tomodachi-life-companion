// SPDX-License-Identifier: GPL-3.0-or-later
// [DEBUT] The four tabs are drawings of the game, read in its layouts: no word. No dependency on Eden.
#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "game_art.h"

namespace tlc::tabs {

// "^w": a drawing in colours. "^s": a mask, drawn in the ink of the game.
struct Icon {
    const char* layout;
    const char* texture;
};
using Set = std::array<Icon, 4>; // Island, residents, relations, items: the order of nav::Page

// The coloured drawings outlined in navy: the family of the menu X, of the encyclopedia, of the photo studio and of the workshop.
// Cards: the lines "island" and "residents" of the menu X; two residents together; the box of treasures.
inline constexpr Set Cards{{{"Island_Menu_00", "XmenuIconIslandInfo^w"},
                            {"Island_Menu_00", "XmenuIconResidentList^w"},
                            {"Button_PhotoPict_00", "Menu_IconPhotoNum_00^w"},
                            {"Menu_ItemBook_00", "UGCEditor_IconCategoryAtelier_04^w"}}};
// Faces: the same family, one resident, then two who talk.
inline constexpr Set Faces{{{"Island_Menu_00", "XmenuIconIslandInfo^w"},
                            {"Menu_SettingEntranceSpace_00", "Menu_IconPlayerSetting^w"},
                            {"MiiTouch_WordsSelect_00", "IconPictL_kuchiguse_00^w"},
                            {"Menu_ItemBook_00", "UGCEditor_IconCategoryAtelier_04^w"}}};
// Lines: the white icons of the categories, as on the bars of our other pages.
inline constexpr Set Lines{{{"MiiEditor_EntranceSpace_00", "MiiEditor_Icon_IslandMii_00^s"},
                            {"UGCEditor_StampSearch_00", "UGCEditor_IconStampMii^s"},
                            {"MiiTouch_PetitPersonality_00", "IconCatGreeting^s"},
                            {"Menu_Item_00", "IconCatOther^s"}}};

inline constexpr const Set& Chosen = Cards; // the one line to change

// One drawing without its clear edges, as large as a tab takes it, with the white edge it has on the orange when
// `chosen`. TabWidth x TabHeight; nullopt: the game does not have it.
std::optional<Picture> Draw(const GameArt& art, const RomReader& read, const AstcDecoder& astc, const Icon& icon, bool chosen);

} // namespace tlc::tabs
