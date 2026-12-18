// SPDX-License-Identifier: GPL-3.0-or-later
#include "sounds.h"

#include <algorithm>
#include <utility>

#include "sound_files.h"
#include "zstd_decode.h"

namespace tlc {
namespace {
constexpr std::size_t MaxArchive = 64 * 1024 * 1024; // the largest of 1.0.0 is 12.6 MB unpacked

// In the order they are read: nearly every touch is in the first one.
constexpr std::array<const char*, 3> Archives{"System_Static", "Mii_Static", "Demo_Static"};
struct Source {
    Sound sound;
    const char* name;
    std::size_t archive;
};
constexpr std::array<Source, SoundCount> Sources{{
    {Sound::Category, "SE_UI_Decide4", 0},
    {Sound::Choose, "SE_UI_Decide5", 0},
    {Sound::Enter, "SE_UI_Decide5_s", 2},
    {Sound::Card, "SE_UI_Open", 1},
    {Sound::Close, "SE_UI_Close", 1},
    {Sound::Page, "SE_UI_PAGE", 0},
    {Sound::Tool, "SE_UI_Decide2", 0},
    {Sound::Centre, "SE_UI_anim_SizeChange_play", 0},
    {Sound::Unlock, "SE_UI_button_uncheck", 0},
    {Sound::Refused, "SE_UI_Down_Short", 0},
    {Sound::Logo, "SE_UI_Decide5_b", 2},
}};
static_assert([] { // in the order of the enum
    for (std::size_t i = 0; i < Sources.size(); ++i)
        if (std::size_t(Sources[i].sound) != i || Sources[i].archive >= Archives.size())
            return false;
    return true;
}());

constexpr std::nullopt_t Quiet = std::nullopt;

// action, done, moved, closed, refused
constexpr std::array Table{
    // tabs, categories, orders
    ActionSound{"tab", Sound::Category, Quiet, Quiet, Quiet},
    ActionSound{"items_shelf", Sound::Category, Quiet, Quiet, Quiet},
    ActionSound{"items_sort", Sound::Category, Quiet, Quiet, Quiet},
    ActionSound{"sheet_switch", Sound::Category, Quiet, Quiet, Quiet},
    ActionSound{"build_shelf", Sound::Category, Quiet, Quiet, Quiet},
    ActionSound{"shop_bar", Sound::Category, Quiet, Quiet, Quiet},
    ActionSound{"studio_tab", Sound::Category, Quiet, Quiet, Quiet},
    ActionSound{"studio_colour", Sound::Category, Quiet, Quiet, Quiet},
    // something is opened or chosen
    ActionSound{"resident_open", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"resident_goto", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"item_open", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"rel_focus", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"rel_pair", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"shop_who", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"shop_ware", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"shop_tip", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"shop_good", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"shop_offer", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"build_card", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"studio_open", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"studio_grid", Sound::Choose, Quiet, Quiet, Quiet},
    ActionSound{"sheet_piece", Sound::Choose, Quiet, Quiet, Quiet},
    // the map and the web
    ActionSound{"map_tap", Sound::Card, ResidentTouchedSound, Sound::Close, Quiet}, // moved: someone who walks there
    ActionSound{"mii_sheet", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"journal_first", Sound::Enter, ResidentTouchedSound, Quiet, Quiet}, // [JOURNAL] moved: to a resident; else the map
    ActionSound{"journal_second", Sound::Enter, ResidentTouchedSound, Quiet, Quiet},
    ActionSound{"mii_go", ResidentTouchedSound, Quiet, Quiet, Sound::Refused}, // refused: the game is busy elsewhere
    ActionSound{"tour_next", ResidentTouchedSound, Quiet, Quiet, Sound::Refused},
    ActionSound{"pair_meet", ResidentTouchedSound, Quiet, Quiet, Sound::Refused},
    ActionSound{"sheet_give", ResidentTouchedSound, Quiet, Quiet, Sound::Refused},
    ActionSound{"rel_tap", Sound::Choose, Sound::Centre, Sound::Close, Quiet},
    // back
    ActionSound{"page_home", Sound::Close, Quiet, Quiet, Quiet},
    ActionSound{"resident_close", Sound::Close, Quiet, Quiet, Quiet},
    ActionSound{"place_close", Sound::Close, Quiet, Quiet, Quiet},
    ActionSound{"item_close", Sound::Close, Quiet, Quiet, Quiet},
    ActionSound{"shop_close", Sound::Close, Quiet, Quiet, Quiet},
    ActionSound{"studio_close", Sound::Close, Quiet, Quiet, Quiet},
    // arrows: one that leads nowhere is not drawn, hence nothing is refused
    ActionSound{"item_step", Sound::Page, Quiet, Quiet, Quiet},
    ActionSound{"shop_step", Sound::Page, Quiet, Quiet, Quiet},
    ActionSound{"build_page", Sound::Page, Quiet, Quiet, Quiet},
    ActionSound{"studio_prev", Sound::Page, Quiet, Quiet, Quiet},
    ActionSound{"studio_next", Sound::Page, Quiet, Quiet, Quiet},
    // big buttons: each is on screen only while it can act; a second touch while the page leaves is no refusal
    ActionSound{"open_build", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"journal_open", Sound::Enter, Quiet, Quiet, Quiet}, // [JOURNAL]
    ActionSound{"place_shop", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"shop_build", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"studio_gallery", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"studio_model", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"studio_folds", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"locate_home", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"locate_item", Sound::Enter, Quiet, Quiet, Quiet},
    ActionSound{"studio_locate", Sound::Enter, Quiet, Quiet, Quiet},
    // the building tool: its buttons keep their place, pale, where the game does not let them act
    ActionSound{"build_place", Sound::Tool, Quiet, Quiet, Sound::Refused},
    ActionSound{"build_tool", Sound::Tool, Quiet, Quiet, Sound::Refused},
    ActionSound{"draw_past", Sound::Tool, Quiet, Quiet, Sound::Refused}, // [DESSIN]
    ActionSound{"draw_tool", Sound::Tool, Quiet, Quiet, Sound::Refused},
    ActionSound{"draw_slot", Sound::Tool, Quiet, Quiet, Sound::Refused},
    // deliberately silent
    ActionSound{"mii_card", Quiet, Quiet, Quiet, Quiet}, // the paper of the card, not a button
    ActionSound{"logo_skip", Quiet, Quiet, Quiet, Quiet}, // the logo's own sound plays once
};

// Third line of the game's own version file: the number its archives carry (as src/catalog.cpp).
std::string ProductNumber(const SoundReader& read) {
    const auto file = read("System/RegionLangMask.txt");
    if (!file)
        return {};
    const std::string text{file->begin(), file->end()};
    std::size_t at = 0;
    for (int line = 0; line < 2; ++line) {
        at = text.find('\n', at);
        if (at == std::string::npos)
            return {};
        ++at;
    }
    const auto end = std::min(text.find_first_not_of("0123456789", at), text.size());
    return end - at <= 6 ? text.substr(at, end - at) : std::string{};
}

// Where an archive may be: with the update's own number, with 1.0.0's, without a number (Mii_Static in
// 1.0.0), then in the game without its update.
std::vector<std::string> PathsOf(const std::string& archive, const std::string& number) {
    const std::string head = "Sound/Resource/" + archive, tail = ".bars.zs";
    std::vector<std::string> out;
    if (!number.empty() && number != "100")
        out.push_back(head + ".Product." + number + tail);
    for (const std::string source : {"", "base:"}) {
        out.push_back(source + head + ".Product.100" + tail);
        out.push_back(source + head + tail);
    }
    return out;
}
} // namespace

const ActionSound* FindActionSound(std::string_view action) {
    const auto at = std::ranges::find(Table, action, &ActionSound::action);
    return at == Table.end() ? nullptr : &*at;
}

std::optional<Sound> SoundOf(std::string_view action, Outcome outcome) {
    const auto* row = FindActionSound(action);
    if (!row)
        return std::nullopt;
    switch (outcome) {
    case Outcome::Done: return row->done;
    case Outcome::Moved: return row->moved;
    case Outcome::Closed: return row->closed;
    case Outcome::Refused: return row->refused;
    case Outcome::Nothing: break;
    }
    return std::nullopt;
}

std::string_view SoundName(Sound sound) {
    return std::size_t(sound) < SoundCount ? Sources[std::size_t(sound)].name : std::string_view{};
}

bool SoundBank::LoadNext(const SoundReader& read, const SoundLog& log) {
    if (archive_ >= Archives.size())
        return false;
    if (!number_)
        number_ = ProductNumber(read);
    const auto here = archive_++;
    const auto missing = [&](const Source& s) {
        return s.archive == here && !ready_[std::size_t(s.sound)].load(std::memory_order_relaxed);
    };
    // An update may carry only part of them: the next place is asked for what is still missing.
    for (const auto& path : PathsOf(Archives[here], *number_)) {
        if (std::ranges::none_of(Sources, missing))
            break;
        auto bytes = read(path);
        if (bytes)
            bytes = ZstdDecode(*bytes, MaxArchive); // the packed one goes away here
        if (!bytes)
            continue;
        for (const auto& s : Sources) {
            if (!missing(s))
                continue;
            const auto at = FindInBars(*bytes, s.name);
            auto pcm = at ? DecodeBwav(*at) : std::nullopt;
            if (!pcm || pcm->rate != Rate)
                continue;
            const auto i = std::size_t(s.sound);
            pcm_[i] = std::move(pcm->mono);
            clips_[i] = {pcm_[i], 1}; // ours: the level of the game's own file, to be compared on the console
            ready_[i].store(true, std::memory_order_release);
        }
    }
    std::string line;
    for (const auto& s : Sources)
        if (missing(s))
            line += std::string{line.empty() ? "TLC sounds not found, silent: " : ", "} + s.name;
    if (!line.empty() && log)
        log(line.c_str());
    return archive_ < Archives.size();
}

bool UnknownActions::Say(std::string_view action) {
    if (FindActionSound(action) || said_.size() >= Most || std::ranges::find(said_, action) != said_.end())
        return false;
    said_.emplace_back(action);
    return true;
}
} // namespace tlc
