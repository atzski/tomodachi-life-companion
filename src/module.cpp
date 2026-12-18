// SPDX-License-Identifier: GPL-3.0-or-later
// Eden Duo module for Tomodachi Life: Living the Dream (010051F0207B2000).
//
// Reads the title's save through the host's read-only save service, and draws the screens with
// the art, the font and the words of the player's own game. The residents' portraits come from a
// copy of the game's own picture, while its list of residents is open; the same copy says which screen
// the game shows (screen_context.h), and the page follows it (context_nav.h). It reads guest memory for one thing,
// where the residents are (live_places.h, [LIVE]), and never writes there.
//
// The pages "batir", "boutique", "atelier" and "logo" have their own files (page_kit.h): nothing of them
// belongs here but their names. Anchors: [BUILD] [SHOP] [STUDIO] [LOGO].
//
// 0.9.0 gives each of these its own class here, its member and its calls, all under its name: [LANG] the
// language, [SOUND] the sounds of the game, [SEEN] what residents have to say, [LIGHT] the light of the hour,
// [WALK] the residents who walk. What they do is in files of their own.
//
// Threads: sample() runs on the tick thread and competes with the game, so it only publishes, and
// takes the copy the host has made. Save files and that copy are read on `worker_`. load_image() runs on the host's asset worker: the
// game's files are opened and every picture is drawn there, but for the island's models: they take
// seconds, so `map_worker_` draws them while the quick map is shown.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef __linux__
#include <sys/resource.h>
#include <unistd.h>
#endif
#ifdef __ANDROID__
#include <dlfcn.h>
#endif

#include "core/mods/modules/dsmod_module_sdk.h"
#include "build_page.h" // [BUILD]
#include "canvas.h"
#include "catalog.h"
#include "context_nav.h"
#include "creations.h"
#include "daylight.h" // [LIGHT]
#include "game_art.h"
#include "inventory.h"
#include "island.h"
#include "island_gestures.h" // [GO]
#include "island_map.h"
#include "language.h" // [LANG]
#include "living_map.h" // [WALK]
#include "live_data.h" // [LIVE]
#include "signs.h"
#include "live_places.h" // [LIVE]
#include "live_world.h" // [LIVE]
#include "loading_icon.h" // [LIGHT]
#include "logo_page.h" // [LOGO]
#include "ask_again.h" // [LOGO]
#include "doorway.h" // [DOOR]
#include "tab_icons.h" // [DEBUT]
#include "map_scene.h"
#include "mii_list.h" // [GO]
#include "motion.h"
#include "draw_page.h" // [DESSIN]
#include "mii_page.h"  // [MII]
#include "journal_page.h" // [JOURNAL]
#include "news_page.h" // [NEWS]
#include "name_match.h" // [SEEN]
#include "pad_driver.h" // [GO]
#include "page_wave.h"  // [WAVE]
#include "places.h"
#include "portraits.h"
#include "relations.h"
#include "resident_seen.h" // [SEEN]
#include "screen_context.h"
#include "shop_page.h"   // [SHOP]
#include "sound_player.h" // [SOUND]
#include "studio_page.h" // [STUDIO]
#include "thoughts.h"     // [SEEN]
#include "transitions.h" // C2
#ifdef TLC_WITNESS // the test package only (tools/build.py temoin)
#include "witness.h"
#endif

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::uint64_t TitleId = 0x010051F0207B2000;
constexpr std::size_t MaxResidents = 70;
constexpr std::size_t MaxBonds = 69;
constexpr std::size_t MaxGameFile = 64 * 1024 * 1024;
constexpr std::size_t MaxSaveFile = 16 * 1024 * 1024;
constexpr auto PollInterval = std::chrono::seconds(5);
constexpr auto ConfirmInterval = std::chrono::milliseconds(500);
constexpr std::uint32_t ProbeEveryTicks = 120;
constexpr auto ArtRetry = std::chrono::seconds(2);
constexpr auto AskInterval = std::chrono::seconds(3); // longer than ArtRetry
constexpr int ArtAttempts = 5;
constexpr auto TellWait = std::chrono::seconds(3); // [LANG] for the save to say its language (ours)
constexpr std::size_t MaxIcons = 1024;                       // icons of sheets kept, at their size (ours)
constexpr std::size_t MaxIconBytes = 24 * 1024 * 1024;       // and their bytes: the least recently used go (ours)
constexpr auto PictureWait = std::chrono::seconds(3);          // a sheet opens without what is still missing
constexpr auto PictureSettle = std::chrono::milliseconds(50);  // from our sink to the host's page
// The page of relations: pictures drawn in advance ("rel.g{i}", repeat on rel.ahead): the faces that
// may move, the cards of the first pairs, then graphs. Ours: the host's one queue never drops a
// request, so few at once, AheadWeight in all (a face 1, anything larger all of it).
constexpr std::size_t GraphsAhead = 4, PairsAhead = 6, FacesAhead = 17;
constexpr std::size_t MaxAhead = 80; // manifest.json, repeat
constexpr int AheadWeight = 3;
constexpr int SlowPictureMs = 300; // a picture this slow is logged (ours)
constexpr std::size_t FirstCards = 3, NextCards = 8;           // cards on screen; cards drawn in advance
// Ours: a save found by a look that follows the previous one by more than that on the console's calendar was
// not written before our eyes (PollInterval, then a sleep).
constexpr auto WatchGap = std::chrono::seconds(10);
constexpr std::uint64_t EpochBytes = 32 * 1024 * 1024;         // half of the host's picture cache
// What is in delivered_ is forgotten once that much has been sent since, unless the snapshot still
// asks for it or it never changes (ours: four times the host's cache of 64 MB).
constexpr std::uint64_t ForgetBytes = 256ull * 1024 * 1024;
// New portraits change the faces on the map, the rows and the sheets: at most one new snapshot for
// them in that time (ours), since every one asks the host for a map of 15 MB again.
constexpr auto FacesEvery = std::chrono::seconds(4);
// The small map of a sheet: the house in the middle (manifest.json, sel.map: 303 x 156).
constexpr int HomeWidth = 303, HomeHeight = 156;
constexpr float HomeCellPx = 12;
// [SEEN] The larger ones of a visit (GameArt::VisitMap), as many cells wide or a few less: ours.
constexpr float VisitCellPx = 20, VisitTallCellPx = 24;
// The map of the island's page: widget "terrain" of manifest.json, 1200 x 800. It opens on
// the residents' houses, at MapHomeZoom unless they need more room; 6 cells around them (ours: room for their markers).
constexpr const char* MapWidget = "terrain";
constexpr double MapWidgetWidth = 1200, MapWidgetHeight = 800;
constexpr int MapMargin = 6;
constexpr double MapHomeZoom = 2.3; // ours: the island fills the screen
// How often the game's picture is copied: tlc::nav::LookPace. No tick for so long: the second screen was
// hidden, and the copy under way shows the past.
constexpr auto LookGap = std::chrono::milliseconds(500);
constexpr std::size_t MaxPortraitFiles = 2 * MaxResidents;
// The pages of package/dualscreen/manifest.json by their number (tlc::nav::Page, "nav.tab"): the tabs in
// their order, then the pages without a tab.
constexpr std::array<const char*, tlc::nav::PageCount> Pages{"ile", "habitants", "relations", "objets",
                                                             "batir", "boutique", "atelier", "news", "journal", "dessin", "mii", "logo"};
// The page whose opacity a published name goes with, by the first word of the name (PublishAlpha).
constexpr std::array<std::string_view, Pages.size()> PagePrefixes{"map.", "sel.", "rel.", "inv.",
                                                                  "build.", "shop.", "studio.", "news.", "journal.", "draw.", "editor.", "logo."};
// Pictures and actions of the pages with their own files: "module:tlc:<word>:", "<word>_".
constexpr std::array<std::string_view, 8> KitWords{"build", "shop", "studio", "news", "journal", "draw", "editor", "logo"}; // Pages[4 + i]
// The widgets that take a finger for long (pan_zoom): no page turns under it. "build.grip" and
// "studio.canvas" are for the pages of those names.
constexpr std::array<const char*, 5> HeldViews{"@view_touch_down:editor.grip", "@view_touch_down:editor.face", // [MII]
                                               "@view_touch_down:terrain", "@view_touch_down:build.grip",
                                               "@view_touch_down:studio.canvas"};
constexpr std::size_t ResidentsPage = 1, RelationsPage = 2, ItemsPage = 3;
// The page of things: how many things one category may show (manifest.json, "item{i}": repeat).
constexpr std::size_t MaxItems = 500;

// The host's ASTC decoder, kept by ConfigureBase; empty until then, or when the host has none.
static_assert(std::is_same_v<tlc::AstcDecoder::Fn, EdenDsmodAstcDecoder>);
std::mutex astc_mutex;
tlc::AstcDecoder astc_decoder;
tlc::AstcDecoder HostAstc() {
    std::scoped_lock lock{astc_mutex};
    return astc_decoder;
}

// The shop a building of the island is (Actor names of RSDB; which screen each opens: the names of the
// Menu_Shop*_00 layouts), Screen::Workshop for the workshop, nullopt for anything else.
std::optional<tlc::Screen> ScreenOfBuilding(std::uint32_t actor) {
    using tlc::Murmur3, tlc::Screen;
    static constexpr std::array<std::pair<std::uint32_t, Screen>, 7> Buildings{{
        {Murmur3("FacilitySupermarket"), Screen::ShopFood},
        {Murmur3("FacilityClothShop"), Screen::ShopClothes},
        {Murmur3("FacilityInteriorShop"), Screen::ShopInterior},
        {Murmur3("FacilityItemShop"), Screen::ShopGoods},
        {Murmur3("FacilityBuildingShop"), Screen::ShopBuilding},
        {Murmur3("FacilityPawnShop"), Screen::ShopTreasure},
        {Murmur3("FacilityAtelier"), Screen::Workshop},
    }};
    for (const auto& [name, screen] : Buildings)
        if (name == actor)
            return screen;
    return std::nullopt;
}
// The category's icon (tlc::ItemsShelf) on the button that opens its page: ours, all icons of the game.
std::size_t ShelfOfShop(tlc::Screen shop) {
    using tlc::Screen;
    return shop == Screen::ShopFood       ? 0
           : shop == Screen::ShopClothes  ? 1
           : shop == Screen::ShopInterior ? 6
           : shop == Screen::ShopBuilding ? 4
           : shop == Screen::Workshop     ? 7
                                          : 3; // things: the goods shop, the buy-back shop
}

// "main" build IDs this module accepts. Nothing here depends on code addresses; the list only
// says which game versions we intend to support. Source of the values: docs/COMPATIBILITY.md.
constexpr std::array Builds{"56BF85BD53541346", "B39FEF373FB12154"};

// What a picture key stands for. Keys carry a digest of what is drawn: a save that changes
// nothing on a picture keeps its key, and the host keeps the picture.
struct Ask {
    enum Kind { Sheet, Tastes, Row, RowSelected, Bond, Heading, Title, Terrain, Graph, Pair, Piece, Face, Key, Visit, Mii } kind; // Piece: B2, `bond` is the piece; Visit: [SEEN]; Mii: [WALK]
    std::size_t resident = 0, bond = 0;
    std::size_t ring = SIZE_MAX;  // Face: GameArt::FacePicture
    float diameter = 0;
    std::optional<float> badge{}, cloud{};
};

struct ResidentKeys {
    std::string sheet, tastes, row, row_selected, map, mii; // mii: [WALK] the small card on the map
    std::string visit, visit_map; // [SEEN] the sheet and the map of the resident the game shows (GameArt::Visit)
    std::vector<std::string> pieces; // B2: the balloon of each piece drawn on the sheet (OutfitIconRect)
    std::vector<std::string> bonds;
    // The page of relations: this resident in the middle, the key of its colours ("": none), and its
    // own face there; for each tie it shows (tlc::ShownBonds order), the slot of the other, the card
    // of the pair, and the other's face around, as it is and chosen.
    std::string graph, colours, middle;
    tlc::RelationLayout layout;
    std::vector<std::uint32_t> ties;
    std::vector<std::string> pairs, around, chosen;
};

struct Portrait {
    tlc::Picture picture;
    std::uint64_t hash;
};

struct Snapshot {
    tlc::Island island;
    tlc::Lang lang = tlc::DefaultLang; // [LANG] of everything written on its pictures, and part of their keys
    std::vector<std::shared_ptr<const Portrait>> portraits; // one per resident; null: never seen
    bool can_see = false;                                   // the host can copy the game's picture
    std::uint32_t generation;                               // of the save
    std::uint32_t ground_of = 0; // [LIVE] what the map is drawn from: a save, or the game's map since
    std::uint32_t revision;                                 // of this snapshot: the save or a portrait
    std::int64_t since_previous; // seconds since the previous generation; -1 for the first
    std::string heading, title, terrain;
    std::uint64_t ground = 0; // digest of what the models show: the map without its faces
    std::uint64_t people = 0; // [WALK] digest of who may walk on it, and of `looks`
    std::vector<std::uint64_t> looks; // [WALK] one per resident: of what its figure is drawn from
    std::optional<std::array<double, 3>> map_home; // zoom, then the centre in fractions of the picture
    std::vector<ResidentKeys> residents;
    std::unordered_map<std::string, Ask> asks;
    std::shared_ptr<const std::vector<std::uint8_t>> player; // Player.sav as read, for the page of things
    std::uint32_t things = 0; // [LIVE] changes with `player`: the game has moved on since that save
    bool has_built = false; // the player has been in the island's editor (Player.LastIslandEditTime)
};

// What the player has in stock, by category, for one save and one attempt at the game's tables.
struct Stock {
    std::uint32_t generation = 0, things = 0; // of its Snapshot
    int catalog_attempts = 0;
    std::array<std::optional<std::vector<std::string>>, tlc::ItemsShelfCount> keys; // nullopt: unavailable
    std::unordered_map<std::string, tlc::OwnedItem> items;                          // by picture key
    // D2: `keys` in each order of the page (tlc::SortedOrder), drawn on the asset worker: the tick
    // only publishes them. Empty where `keys` is nullopt.
    std::array<std::array<std::vector<std::string>, tlc::ItemsSortCount>, tlc::ItemsShelfCount> sorted;
    std::array<bool, tlc::ItemsShelfCount> priced{}; // [SHOP] tlc::ShownPrice of one of its things at least
};

class Digest {
public:
    Digest& operator<<(std::int64_t v) {
        for (int i = 0; i < 8; ++i)
            Byte(std::uint8_t(std::uint64_t(v) >> (8 * i)));
        return *this;
    }
    Digest& operator<<(const std::string& s) {
        *this << std::int64_t(s.size());
        for (const char c : s)
            Byte(std::uint8_t(c));
        return *this;
    }
    template <class T>
    Digest& operator<<(const std::optional<T>& v) {
        *this << std::int64_t{v.has_value()};
        return v ? *this << std::int64_t(*v) : *this;
    }
    std::string Key(const char* kind) const {
        char text[48];
        std::snprintf(text, sizeof text, "module:tlc:%s:%016llx", kind, static_cast<unsigned long long>(hash_));
        return text;
    }
    std::uint64_t Value() const { return hash_; }

private:
    friend std::uint64_t PortraitKey(const tlc::Island&, const tlc::Resident&);
    void Byte(std::uint8_t b) {
        hash_ = (hash_ ^ b) * 0x100000001B3ull;
    }
    std::uint64_t hash_ = 0xCBF29CE484222325ull;
};

// Whose portrait it is. Another island, or a new resident in the same slot, has another key.
std::uint64_t PortraitKey(const tlc::Island& island, const tlc::Resident& r) {
    Digest d;
    d << island.name.value_or("") << r.slot << r.name;
    return d.hash_;
}

// Where Eden Duo keeps what companions remember: <its data>/dualscreen/persist/<title>. The host
// gives no path, so it is found from the place our own library was loaded from:
// /data/user/<n>/<application>/code_cache/... Empty when that does not look as expected.
std::filesystem::path PortraitFolder() {
#ifdef __ANDROID__
    static const char here = 0;
    Dl_info info{};
    if (!dladdr(&here, &info) || !info.dli_fname)
        return {};
    std::vector<std::string> parts;
    for (const auto& part : std::filesystem::path{info.dli_fname})
        parts.push_back(part.string());
    const auto at = std::ranges::find(parts, "code_cache");
    if (at == parts.end() || at - parts.begin() < 3)
        return {};
    const auto& user = *(at - 2);
    const bool numbered = !user.empty() && user.find_first_not_of("0123456789") == std::string::npos;
    const auto data = std::filesystem::path{"/storage/emulated"} / (numbered ? user : "0") / "Android/data" /
                      *(at - 1) / "files";
    std::error_code error;
    if (!std::filesystem::is_directory(data, error))
        return {};
    return data / "dualscreen/persist/010051F0207B2000/portraits";
#else
    const char* folder = std::getenv("TLC_PORTRAITS"); // tests
    return folder ? std::filesystem::path{folder} : std::filesystem::path{};
#endif
}

// A small number written alone after `prefix`, as in "module:tlc:shelves:2".
std::optional<std::size_t> NumberAfter(std::string_view text, std::string_view prefix) {
    if (!text.starts_with(prefix) || text.size() == prefix.size() || text.size() > prefix.size() + 3)
        return std::nullopt;
    std::size_t n = 0;
    for (const char c : text.substr(prefix.size())) {
        if (c < '0' || c > '9')
            return std::nullopt;
        n = n * 10 + std::size_t(c - '0');
    }
    return n;
}

std::size_t IndexOfSlot(const tlc::Island& island, std::uint32_t slot) {
    const auto it = std::ranges::find(*island.residents, slot, &tlc::Resident::slot);
    return it == island.residents->end() ? SIZE_MAX : std::size_t(it - island.residents->begin());
}

const tlc::Resident* FindSlot(const tlc::Island& island, std::uint32_t slot) {
    const auto i = IndexOfSlot(island, slot);
    return i == SIZE_MAX ? nullptr : &(*island.residents)[i];
}

// The sheet tells the player to open the game's list only when that can give this resident a face:
// two residents with one name cannot be told apart there.
bool CanFind(const Snapshot& snap, const tlc::Resident& r) {
    return snap.can_see && std::ranges::count(*snap.island.residents, r.name, &tlc::Resident::name) == 1;
}

// Runs on the worker, once per snapshot.
void NameKeys(Snapshot& snap) {
    const auto& island = snap.island;
    const auto lang = std::int64_t(snap.lang); // in the key of every picture with a text
    const auto add = [&](std::string key, Ask ask) {
        snap.asks[key] = ask;
        return key;
    };
    const auto face = [&](std::size_t i) {
        return i < snap.portraits.size() && snap.portraits[i] ? std::int64_t(snap.portraits[i]->hash) : 0;
    };
    Digest head;
    head << island.name.value_or("") << island.name.has_value() << island.money_raw
         << island.in_euros << lang << island.language; // the money: GameArt::IslandTitle
    snap.heading = add(head.Key("head"), {Ask::Heading});
    snap.title = add(head.Key("title"), {Ask::Title}); // the island's page: name and money, in words of its language
    // Everything the map shows: floors, objects, and the houses with their residents' types; then faces,
    // which the models do not need.
    Digest ground;
    if (island.floor) {
        for (const auto v : *island.floor)
            ground << v;
        for (const auto& o : island.placed.value_or(std::vector<tlc::PlacedObject>{}))
            ground << o.actor << o.cell.x << o.cell.y << o.rot_y << o.creation;
        for (std::size_t i = 0; island.residents && i < island.residents->size(); ++i) {
            const auto& r = (*island.residents)[i];
            ground << r.house.has_value() << (r.house ? r.house->x * 1000 + r.house->y : 0) << r.personality;
        }
        snap.ground = ground.Value();
        for (std::size_t i = 0; island.residents && i < island.residents->size(); ++i)
            ground << face(i);
        snap.terrain = add(ground.Key("terrain"), {Ask::Terrain, SIZE_MAX});
    }
    if (const auto houses = tlc::HousesArea(island)) {
        const double wide = houses->x1 - houses->x0 + 1 + 2 * MapMargin, high = houses->y1 - houses->y0 + 1 + 2 * MapMargin;
        const double zoom = std::max(tlc::MapMinZoom, std::min({MapHomeZoom, tlc::MapWidth / wide,
                                                    tlc::MapHeight / tlc::MapSquash / high}));
        snap.map_home = {{zoom, (houses->x0 + houses->x1 + 1) / 2.0 / tlc::MapWidth,
                          tlc::MapV((houses->y0 + houses->y1 + 1) / 2.0)}};
    }
    if (!island.residents)
        return;
    std::unordered_map<std::size_t, tlc::RelationLayout> layouts; // by number of ties
    Digest people; // [WALK]
    people << island.name.value_or("");
    snap.looks.clear();
    for (std::size_t i = 0; i < island.residents->size(); ++i) {
        const auto& r = (*island.residents)[i];
        ResidentKeys keys;
        Digest row;
        row << lang << r.slot << r.name << r.satisfaction_level << r.personality << face(i);
        Digest sheet = row; // its language with it
        row << std::int64_t(r.trouble.value_or(0) != 0); // [SEEN] its name leaves room for the bubble
        keys.row = add(row.Key("row"), {Ask::Row, i});
        keys.row_selected = add(row.Key("row+"), {Ask::RowSelected, i});
        // Foods: what they are, and which the player gave (only those are shown).
        Digest tastes;
        const auto& food = r.food;
        tastes << lang << food.ultra_best << food.best << food.worst << food.ultra_worst << food.ranked.has_value();
        for (const auto id : food.ranked.value_or(std::array<std::uint32_t, 3>{}))
            tastes << std::int64_t{id};
        tastes << r.given_food.has_value();
        for (std::size_t b = 0; r.given_food && b < r.given_food->size(); ++b)
            if ((*r.given_food)[b])
                tastes << std::int64_t(b);
        keys.tastes = add(tastes.Key("tastes"), {Ask::Tastes, i});
        sheet << r.satisfaction_meter << r.feeling << r.feminine << r.birthday.has_value()
              << (r.birthday ? r.birthday->day * 100 + r.birthday->month : 0) << r.house.has_value()
              << r.bonds.has_value() << (r.bonds && r.bonds->empty()) << CanFind(snap, r) << keys.tastes
              << r.fullness << r.birth_year << island.today.has_value()
              << (island.today ? (std::int64_t{island.today->year} * 100 + island.today->month) * 100 + island.today->day : 0)
              << r.outfit.has_value();
        for (const auto& g : r.outfit.value_or(std::vector<tlc::Garment>{}))
            sheet << std::int64_t(g.part) << std::int64_t{g.key} << g.color;
        keys.sheet = add(sheet.Key("sheet"), {Ask::Sheet, i});
        // [SEEN] The same one opened by the game: without what its card shows, its ties but the first three.
        const bool more = r.bonds && r.bonds->size() > tlc::GameArt::CardBonds;
        Digest visit = sheet;
        visit << std::int64_t(more);
        keys.visit = add(visit.Key("visit"), {Ask::Visit, i, more});
        keys.mii = add(sheet.Key("mii"), {Ask::Mii, i}); // [WALK]
        Digest look; // [WALK]
        look << r.slot << face(i) << r.personality << r.outfit.has_value() << r.char_info.has_value();
        for (const auto& g : r.outfit.value_or(std::vector<tlc::Garment>{}))
            look << std::int64_t(g.part) << std::int64_t{g.key} << g.color;
        for (const auto b : r.char_info.value_or(std::vector<std::uint8_t>{}))
            look << std::int64_t{b};
        snap.looks.push_back(look.Value());
        people << std::int64_t(look.Value()) << r.house.has_value() << (r.house ? r.house->x * 1000 + r.house->y : 0);
        // B2: the name of a piece, in the words of its language (FactsOf, as the sheet).
        for (std::size_t k = 0; r.outfit && k < std::min(r.outfit->size(), tlc::OutfitIconMax); ++k) {
            Digest piece = sheet;
            piece << std::int64_t(k);
            keys.pieces.push_back(add(piece.Key("piece"), {Ask::Piece, i, k}));
        }
        if (r.house && island.floor) {
            Digest home = ground;
            home << r.house->x << r.house->y;
            keys.map = add(home.Key("home"), {Ask::Terrain, i});
            home << std::int64_t(more); // [SEEN]
            keys.visit_map = add(home.Key("visit"), {Ask::Terrain, i, more ? std::size_t(1) : 2});
        }
        for (std::size_t k = 0; r.bonds && k < std::min(r.bonds->size(), MaxBonds); ++k) {
            const auto& b = (*r.bonds)[k];
            const auto* other = FindSlot(island, b.slot);
            Digest bond;
            bond << lang << (other ? other->name : "") << (other && other->feminine) << std::int64_t(b.kin)
                 << std::int64_t(b.social) << b.fighting << b.meter
                 << std::int64_t(tlc::LoveOf(b)) << face(IndexOfSlot(island, b.slot));
            keys.bonds.push_back(add(bond.Key("bond"), {Ask::Bond, i, k}));
        }
        // The page of relations: names, faces and ties of everyone it shows, both ways for a pair.
        const auto tie = [](Digest& d, const tlc::Bond* b) {
            d << std::int64_t(b != nullptr);
            if (b)
                d << std::int64_t(b->kin) << std::int64_t(b->social) << b->fighting << b->meter
                  << std::int64_t(tlc::LoveOf(*b));
        };
        const auto alone = [&](std::size_t who, std::size_t ring, const tlc::RelationNode& n, bool fighting, bool secret) {
            const bool clouded = secret && keys.layout.words_below; // the one in love, as GameArt::Relations
            const auto badge = fighting ? std::optional{tlc::RelationBadgeOf(n, clouded).y - n.y} : std::nullopt;
            const auto cloud = clouded ? std::optional{tlc::RelationCloudOf(n).y - n.y} : std::nullopt;
            Digest d;
            d << face(who) << std::int64_t(ring) << std::int64_t(std::lround(n.diameter * 10))
              << std::int64_t(badge ? std::lround(*badge * 10) : 0);
            if (cloud)
                d << lang << std::int64_t(std::lround(*cloud * 10));
            return add(d.Key("relface"), {Ask::Face, who, 0, ring, n.diameter, badge, cloud});
        };
        Digest graph;
        graph << lang << r.slot << r.name << face(i) << r.bonds.has_value();
        const auto shown = tlc::ShownBonds(island, r);
        if (!layouts.contains(shown.size()))
            layouts.emplace(shown.size(), tlc::LayOutRelations(shown.size()));
        keys.layout = layouts.at(shown.size());
        const auto loves = [](const tlc::Bond& b) { return tlc::LoveOf(b) == tlc::Love::Loves || tlc::LoveOf(b) == tlc::Love::Mutual; };
        keys.middle = alone(i, tlc::GameArt::RingWhite, keys.layout.middle, false,
                            std::ranges::any_of(shown, [&](std::size_t k) { return loves((*r.bonds)[k]); }));
        std::uint32_t colours = 0; // the ties of the page, a bit each
        for (const auto k : shown) {
            const auto& b = (*r.bonds)[k];
            const auto other = IndexOfSlot(island, b.slot);
            const auto& o = (*island.residents)[other];
            graph << o.slot << o.name << o.feminine << face(other);
            tie(graph, &b);
            Digest pair;
            pair << lang << r.slot << r.name << r.feminine << face(i) << r.bonds.has_value() << o.slot
                 << o.name << o.feminine << face(other) << o.bonds.has_value();
            tie(pair, &b);
            tie(pair, tlc::TieTo(o, r.slot));
            keys.pairs.push_back(add(pair.Key("pair"), {Ask::Pair, i, k}));
            const auto& node = keys.layout.around[keys.ties.size()];
            const bool loved = tlc::LoveOf(b) == tlc::Love::Loved || tlc::LoveOf(b) == tlc::Love::Mutual;
            keys.around.push_back(alone(other, std::size_t(tlc::ShownTie(b)), node, b.fighting.value_or(false), loved));
            keys.chosen.push_back(alone(other, tlc::GameArt::RingSelected, node, b.fighting.value_or(false), loved));
            keys.ties.push_back(b.slot);
            colours |= 1u << unsigned(tlc::ShownTie(b)) | (tlc::LoveOf(b) != tlc::Love::None ? 1u << 31 : 0u);
        }
        keys.graph = add(graph.Key("graph"), {Ask::Graph, i});
        if (!shown.empty() && !keys.layout.words_below) {
            Digest key;
            key << lang << std::int64_t{colours};
            keys.colours = add(key.Key("relkey"), {Ask::Key, i});
        }
        snap.residents.push_back(std::move(keys));
    }
    snap.people = people.Value();
}

struct SaveFiles {
    std::vector<std::uint8_t> player, mii, map;
    bool operator==(const SaveFiles&) const = default;
};

// ---- 0.9.0: one block per package ---------------------------------------------------------------
// A package works in its own files and, here, in its own class: its state, and what the module calls at the
// places marked with its name. The threads are those said at the head of this file.

// [LANG] The language of a save, and all that is read of the game in it. One language at a time: the art with its fonts,
// the words, the catalogue and the snapshot change together (Companion::Speak), while nothing is drawn.
class LanguageBlock {
public:
    struct Pack {
        std::shared_ptr<const tlc::GameArt> art;
        std::shared_ptr<const tlc::Messages> words;
        std::shared_ptr<const tlc::Catalog> catalog; // null: not asked for
    };
    static tlc::Lang Of(const tlc::Island& island) {
        return tlc::LanguageOf(island.language, !island.name.value_or("").empty() || (island.residents && !island.residents->empty()));
    }
    // Tick thread. "ui.lang" ends the keys of the pictures with words that the manifest names itself.
    void Sample(const EdenDsmodHostApi& host, tlc::Lang lang) { host.publish_i64(host.userdata, "ui.lang", std::int64_t(lang)); }

    // Everything in the language the save asks for; the rest of `art` is kept. nullopt: not all of it could be read.
    // Its language is art->Language(): English when the fonts of that one cannot be read.
    static std::optional<Pack> Load(const tlc::RomReader& read, const tlc::GameArt& art, tlc::Lang asked, bool tables) {
        Pack out;
        const tlc::RomReader plain = [&](const std::string& path) { return read("base:" + path); }; // the game without its mods
        for (const auto* from : {&read, &plain})
            if (!out.art)
                out.art = art.In(*from, asked);
        if (!out.art)
            return std::nullopt;
        const auto code = CodeOf(out.art->Language());
        out.words = std::make_shared<const tlc::Messages>(tlc::GameArt::LoadWords(read, code));
        if (out.words->empty())
            return std::nullopt;
        if (tables) {
            auto catalog = tlc::Catalog::Load(read, code);
            if (!catalog)
                return std::nullopt;
            out.catalog = std::make_shared<const tlc::Catalog>(std::move(*catalog));
        }
        return out;
    }

    // Under Companion::mutex_: what the last save asked for, and what is spoken for it.
    bool Speaks(tlc::Lang asked) const { return asked_ == asked; }
    tlc::Lang For(tlc::Lang asked) const { return asked_ ? spoken_ : asked; } // nothing loaded yet: as asked
    void Set(tlc::Lang asked, tlc::Lang spoken) { asked_ = asked, spoken_ = spoken, attempts_ = 0; }
    bool MayTry() { return attempts_ < ArtAttempts && ++attempts_; }

private:
    std::optional<tlc::Lang> asked_;
    tlc::Lang spoken_ = tlc::DefaultLang;
    int attempts_ = 0; // failures in a row: the language before stays, whole
};

// [SOUND] The sounds of the game under the finger.
class SoundBlock {
public:
    void Sample(const EdenDsmodHostApi& host) { // tick thread
        if (const auto news = player_.News())
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, news->c_str());
        for (const auto sound : std::exchange(heard_, {}))
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("TLC heard " + std::string{tlc::SoundName(sound)}).c_str());
        if (!unknown_.empty())
            host.log(host.userdata, EDEN_DSMOD_LOG_WARNING, ("TLC no sound is chosen for the action " + std::exchange(unknown_, {})).c_str());
    }
    // The host's thread: every action, and what it did.
    void OnAction(std::string_view action, tlc::Outcome outcome) {
        if (const auto sound = tlc::SoundOf(action, outcome))
            Play(*sound);
        else if (actions_.Say(action))
            unknown_ = action;
    }
    // The first page, `frame` of its logo: its sound once, when the name lands, or a moment later if it is being
    // read; else never.
    void Logo(int frame, int lands) {
        if (logo_ || frame < lands)
            return;
        logo_ = frame > lands + LogoPatience || player_.Bank().Get(tlc::LogoSound) != nullptr;
        if (logo_ && frame <= lands + LogoPatience)
            Play(tlc::LogoSound);
    }
    // Map worker: one archive of the game, read by pieces. Whether another one remains.
    bool Load(const EdenDsmodHostApi& host) {
        const auto read = [&](const std::string& path) { return Pieces(host, path); };
        return player_.LoadNext(read, [&](const char* line) { host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line); }) && !stop_;
    }
    void Stop() { stop_ = true; } // ~Companion, before the workers are joined

private:
    void Play(tlc::Sound sound) {
        player_.Play(sound);
#ifndef __ANDROID__
        if (std::getenv("TLC_HEARD")) // tests: there is no output here
            heard_.push_back(sound);
#endif
    }
    std::vector<tlc::Sound> heard_;
    static constexpr std::size_t Piece = 1 << 20; // the host answers nobody else meanwhile
    static constexpr int LogoPatience = 15;       // frames; ours
    // A whole file, a piece at a time; nullopt too when the module is closing.
    std::optional<tlc::ByteVector> Pieces(const EdenDsmodHostApi& host, const std::string& path) const {
        const auto size = host.read_romfs ? host.read_romfs(host.userdata, path.c_str(), 0, nullptr, 0) : 0;
        if (size == 0 || size > MaxGameFile)
            return std::nullopt;
        tlc::ByteVector out(size);
        for (std::size_t at = 0; at < size; at += Piece) {
            const auto n = std::min(Piece, size - at);
            if (stop_ || host.read_romfs(host.userdata, path.c_str(), at, out.data() + at, n) != n)
                return std::nullopt;
        }
        return out;
    }
    tlc::SoundPlayer player_;
    tlc::UnknownActions actions_;
    std::string unknown_;
    bool logo_ = false;
    std::atomic<bool> stop_{false};
};

// [SEEN] What residents have to say, and the one the game shows.
class SeenBlock {
public:
    // Asset worker, the game's files just opened: its table of what residents can have to say.
    void Open(const tlc::CatalogReader& read) {
        auto table = tlc::thoughts::Load(read);
        if (!table)
            return; // kept if there was one; without it, the bubbles are white (Unknown)
        std::scoped_lock lock{mutex_};
        table_ = std::make_shared<const tlc::thoughts::Table>(std::move(*table));
    }

    // Any thread. The troubles of the game; null: its table cannot be read.
    std::shared_ptr<const tlc::thoughts::Table> Troubles() {
        std::scoped_lock lock{mutex_};
        return table_;
    }

    struct Moment {
        std::int64_t frame;  // of the wave's clock, which stands still while something else moves
        std::int64_t now;    // the console's clock, Unix seconds
        std::uint8_t list;   // opacity of the pages with the list of residents
        std::size_t sheet;   // whose sheet is shown; SIZE_MAX: none
        int sheet_fx;        // its opacity
    };
    // Tick thread; null: no save yet. Publishes the bubble of each row and of the sheet, and what to load ahead.
    void Sample(const EdenDsmodHostApi& host, const Snapshot* snap, const Moment& at) {
        using namespace tlc::thoughts;
        if (!snap || !snap->island.residents)
            return;
        std::shared_ptr<const Table> table;
        {
            std::scoped_lock lock{mutex_};
            table = table_;
        }
        frame_ = at.frame;
        drawing_ = DrawingAt(at.frame);
        void* u = host.userdata;
        const auto& residents = *snap->island.residents;
        const auto count = std::min(residents.size(), MaxResidents);
        over_.assign(count, std::nullopt);
        std::array<bool, 6> kinds{};
        char name[32];
        for (std::size_t i = 0; i < count; ++i) {
            const auto kind = KindOf(residents[i], table.get(), at.now);
            if (kind)
                kinds[std::size_t(*kind)] = true;
            const auto shown = bubbles_[residents[i].slot].Step(kind, at.frame);
            over_[i] = shown;
            if (!shown)
                continue;
            std::snprintf(name, sizeof name, "r%zu.mark_on", i);
            host.publish_i64(u, name, 1);
            std::snprintf(name, sizeof name, "r%zu.mark", i);
            host.publish_text(u, name, KeyOf(shown->kind, drawing_, RowSide).c_str());
            std::snprintf(name, sizeof name, "r%zu.mark_s", i);
            host.publish_i64(u, name, shown->scale);
            std::snprintf(name, sizeof name, "r%zu.mark_fx", i);
            host.publish_i64(u, name, tlc::fx::Mul(at.list, std::uint8_t(shown->alpha)));
        }
        host.publish_i64(u, "mark.dy", Lift(at.frame));
        const auto over = Over(at.sheet);
        host.publish_i64(u, "sel.mark_on", over.has_value());
        if (over) {
            host.publish_text(u, "sel.mark", KeyOf(over->kind, drawing_, SheetSide).c_str());
            host.publish_i64(u, "sel.mark_s", over->scale);
            host.publish_i64(u, "sel.mark_fx", tlc::fx::Mul(std::uint8_t(at.sheet_fx), std::uint8_t(over->alpha)));
        }
        if (kinds != ahead_of_) {
            ahead_of_ = kinds;
            ahead_.clear();
            for (std::size_t k = 0; k < kinds.size(); ++k)
                for (int d = 0; kinds[k] && d < Drawings; ++d)
                    for (const int side : {RowSide, SheetSide})
                        ahead_.emplace_back("mark.a" + std::to_string(ahead_.size()), KeyOf(Kind(k), d, side));
        }
        for (const auto& [bind, key] : ahead_)
            host.publish_text(u, bind.c_str(), key.c_str());
        host.publish_i64(u, "mark.ahead", std::int64_t(ahead_.size()));
    }
    // After Sample, for who draws a resident elsewhere (the figures of the map): the bubble over the resident of
    // that index, its picture being KeyOf(kind, Drawing(), side), its size scale, "mark.dy" its height.
    std::optional<tlc::thoughts::Shown> Over(std::size_t index) const { return index < over_.size() ? over_[index] : std::nullopt; }
    int Drawing() const { return drawing_; }
    std::int64_t Frame() const { return frame_; }
    const std::array<bool, 6>& Kinds() const { return ahead_of_; } // which ones someone has, as indexes of Kind

    // Asset worker.
    static std::optional<tlc::Picture> Draw(const tlc::GameArt& art, std::string_view key) {
        const auto wanted = tlc::thoughts::ReadKey(key);
        return wanted ? art.Marker(wanted->kind, wanted->drawing, wanted->side) : std::nullopt;
    }
    // Tick thread: a copy of the game's picture; null: none. Is the card of a resident there, and has its name
    // changed? Then the worker reads it: the tick only cuts the name out. Not on a screen known to be another one.
    void Look(const std::uint8_t* frame, const tlc::Seen& seen, const std::shared_ptr<const Snapshot>& snap,
              const std::shared_ptr<const tlc::GameArt>& art) {
        if (!frame) { // no copy says nobody: the page then leaves as after any other screen that cannot be read
            std::scoped_lock lock{mutex_};
            visit_.Read(++copy_, std::nullopt);
            return;
        }
        ++copy_;
        const bool facing = seen.screen == tlc::Screen::MiiTouch;
        const bool maybe = seen.screen == tlc::Screen::MiiTouch || seen.screen == tlc::Screen::Unknown ||
                           seen.screen == tlc::Screen::Island; // the card may come without its discs
        auto crop = maybe && snap && snap->island.residents && art ? tlc::CutCardName(frame) : tlc::NameCrop{};
        const auto ink = crop.rgba.empty() ? tlc::NameCrop::Ink{} : crop.Letters();
        std::scoped_lock lock{mutex_};
        if (!ink.MayBeName()) {
            card_ = 0;
            visit_.Read(copy_, std::nullopt);
            return;
        }
        if (names_of_ != snap->generation) { // the slots may have changed hands
            names_of_ = snap->generation;
            visit_.Forget();
            card_ = 0;
        }
        if (ink.hash == card_) { // the same letters: the same answer
            if (answered_)
                visit_.Read(copy_, answer_, facing && whole_ ? card_ : 0);
            return;
        }
        if (asked_)
            return; // busy with the one before: this copy says nothing
        card_ = ink.hash;
        answered_ = false;
        asked_ = Asked{std::move(crop), snap, art, copy_, facing};
        if (!worker_.joinable())
            worker_ = std::thread{[this] { Run(); }};
        wake_.notify_all();
    }
    // Tick thread: the resident whose card the game shows, for the page (context_nav.h), or that it is none of ours any
    // more; nullopt: nobody for certain. `context`: the one under way.
    std::optional<tlc::nav::Claim> Claim(int context) {
        std::scoped_lock lock{mutex_};
        return visit_.Claim(context);
    }
    bool Doubting() {
        std::scoped_lock lock{mutex_};
        return visit_.Doubting();
    }
    void OnAction(std::string_view, std::int64_t, bool) {}
    void Stop() {
        {
            std::scoped_lock lock{mutex_};
            stop_ = true;
        }
        wake_.notify_all();
        if (worker_.joinable())
            worker_.join();
    }

private:
    struct Asked {
        tlc::NameCrop crop;
        std::shared_ptr<const Snapshot> snap;
        std::shared_ptr<const tlc::GameArt> art;
        std::uint64_t copy;
        bool facing; // the two discs of a resident faced are there
    };
    void Run() {
#ifdef __linux__
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 10);
#endif
        std::optional<tlc::CardNames> names;
        std::uint32_t of = 0;
        const tlc::GameArt* art = nullptr;
        for (;;) {
            std::unique_lock lock{mutex_};
            wake_.wait(lock, [this] { return stop_ || asked_; });
            if (stop_)
                return;
            const auto asked = *asked_;
            lock.unlock();
            std::optional<std::uint32_t> slot;
            bool read = false;
            const bool whole = asked.crop.Whole(asked.crop.Letters());
            try {
                const auto& residents = *asked.snap->island.residents;
                if (!names || of != asked.snap->generation || art != asked.art.get()) {
                    std::vector<std::string> list;
                    for (const auto& r : residents)
                        list.push_back(r.name);
                    names.emplace(asked.art, list);
                    of = asked.snap->generation, art = asked.art.get();
                }
                if (const auto who = names->Read(asked.crop))
                    slot = residents[*who].slot;
                read = true;
            } catch (const std::exception&) { // out of memory: nobody
                names.reset();
            }
            lock.lock();
            asked_.reset();
            if (names_of_ == asked.snap->generation && card_ != 0) { // still that save, and still a card
                answer_ = slot, answered_ = true;
                whole_ = whole && read;
                visit_.Read(asked.copy, slot, asked.facing && whole_ ? card_ : 0);
            }
        }
    }

    std::mutex mutex_; // table_, then all of the card
    std::shared_ptr<const tlc::thoughts::Table> table_;
    std::condition_variable wake_;
    std::thread worker_;
    bool stop_ = false, answered_ = false, whole_ = false; // whole_: nothing covers those letters (NameCrop::Whole)
    std::optional<Asked> asked_;         // what the worker reads, or is to read
    std::optional<std::uint32_t> answer_; // to `card_`, once answered_
    std::uint64_t card_ = 0, copy_ = 0;  // the letters last read (NameCrop::Ink::hash), 0: no card; the copies looked at
    std::uint32_t names_of_ = 0;         // the save's generation
    tlc::seen::Visit visit_;
    std::map<std::uint32_t, tlc::thoughts::Bubble> bubbles_; // by slot, at most one per slot of the save
    std::vector<std::optional<tlc::thoughts::Shown>> over_;  // by resident
    std::int64_t frame_ = 0;
    int drawing_ = 0;
    std::array<bool, 6> ahead_of_{};                          // the kinds someone has, and
    std::vector<std::pair<std::string, std::string>> ahead_;  // their pictures to load ahead: the bind, the key
};

// [GO] The keys of the game's pad, pressed for the player after a touch (pad_driver.h), and the way to a resident through
// the game's own list (mii_list.h).
class GoBlock {
public:
    tlc::pad::Driver driver; // tick thread, like everything here but Run

    // Where and when the finger touched.
    struct Touched {
        tlc::Seen seen;
        bool going = false; // a journey was under way
        std::int64_t at = 0;
        std::optional<std::uint32_t> facing; // the resident whose card the game shows, by slot
    };
    // False, for all of them: not a key is pressed, the game is somewhere we do not start from.
    bool Start(const Snapshot& snap, std::size_t resident, const Touched& touch) {
        if (Toward({Aim::There, (*snap.island.residents)[resident].slot}))
            return true;
        const auto from = From(snap, resident, touch);
        auto journey = from ? JourneyTo(snap, resident) : nullptr;
        return journey && Begin(journey, nullptr, tlc::mii_list::Plan(journey, *from), tlc::mii_list::SearchLimit, touch.at, Aim::There);
    }
    // What a journey is for, and to whom. The same asked for again while it is under way changes nothing to it.
    struct Aim {
        enum What : std::uint8_t { Other, There, Food, Clothes } what = Other;
        std::uint32_t slot = 0;
        bool operator==(const Aim&) const = default;
    };
    bool Toward(const Aim& aim) const { return Going() && aim.what != Aim::Other && aim == aim_; }
    // Every action of the player and every finger on a view, before it does anything: what ends by it is settled here,
    // not taken for the end of what it may start.
    void Stopped(tlc::pad::Owner by = tlc::pad::Owner::None) {
        driver.Touched(by);
        Settle();
        if (!driver.Busy())
            sight_->arm = tlc::gestures::Sight::Arm::None;
    }
    // The next one who has something to say. `talks`: by place in the save.
    bool Next(const Snapshot& snap, const std::vector<bool>& talks, const Touched& touch) {
        const auto& residents = *snap.island.residents;
        if (!tlc::mii_list::StartOf(touch.seen.screen, touch.going))
            return false;
        const auto people = People(snap, talks);
        auto next = tour_.Next(people, touch.facing);
        if (!next.go && next.any) // all seen: from the first again, for what is still to be settled
            next = tour_.Next(people, touch.facing);
        const auto at = next.go ? std::ranges::find(residents, *next.go, &tlc::Resident::slot) : residents.end();
        if (at == residents.end())
            return false;
        touring_ = Start(snap, std::size_t(at - residents.begin()), touch);
        if (!touring_)
            tour_.Ended(false, true); // not their fault
        return touring_;
    }
    int ToSee(const Snapshot& snap, const std::vector<bool>& talks) const {
        const auto people = People(snap, talks);
        const int left = tour_.Left(people);
        return left ? left : int(std::ranges::count_if(people, [](const auto& p) { return p.matter != 0; }));
    }
    // To the first, who hangs from the player's hand. The second is for the player to choose (gestures::MeetSecond).
    bool Meet(const Snapshot& snap, std::size_t first, std::size_t second, const Touched& touch) {
        const auto from = From(snap, first, touch);
        if (!tlc::gestures::MeetOn || !from || !CanFind(snap, (*snap.island.residents)[second]))
            return false;
        auto meeting = std::make_shared<tlc::gestures::Meeting>();
        meeting->first = JourneyTo(snap, first), meeting->second = JourneyTo(snap, second);
        return Begin(meeting->first, meeting, tlc::gestures::Meet(meeting, *from, sight_), tlc::gestures::MeetLimit, touch.at);
    }
    // To the game's list of what that resident can be given. Not a key in there: the player chooses, and buys.
    bool Give(const Snapshot& snap, std::size_t resident, tlc::gestures::Gift gift, const Touched& touch) {
        if (!tlc::gestures::GiveOn)
            return false;
        const tlc::gestures::Sheet what{gift};
        if (touch.seen.screen == tlc::Screen::MiiTouch)
            return touch.facing == (*snap.island.residents)[resident].slot && Quick(tlc::gestures::FacingFor(what, sight_), touch.at);
        const auto aim = gift == tlc::gestures::Gift::Food ? Aim::Food : gift == tlc::gestures::Gift::Clothes ? Aim::Clothes : Aim::Other;
        if (Toward({aim, (*snap.island.residents)[resident].slot}))
            return true;
        const auto from = From(snap, resident, touch);
        auto journey = from ? JourneyTo(snap, resident) : nullptr;
        return journey && Begin(journey, nullptr, tlc::gestures::VisitFor(what, journey, *from, sight_), tlc::gestures::VisitLimit, touch.at, aim);
    }
    // A line of the game's menu: one of four that only open a screen.
    bool Open(tlc::gestures::Line line, const Touched& touch) {
        auto steps = tlc::gestures::ShortcutsOn ? tlc::gestures::Shortcut(line, touch.seen.screen, sight_) : std::nullopt;
        return steps && Quick(std::move(*steps), touch.at);
    }
    // The game's own cursor onto an article of its shop: the cross only.
    bool Seek(tlc::ShopPage::Sought wanted, std::int64_t touch) {
        auto seek = std::make_shared<tlc::shop::Seek>();
        seek->owner = tlc::pad::Owner::Shop, seek->store = wanted.store, seek->target = wanted.hash, seek->articles = *wanted.articles;
        const auto to = std::ranges::find(seek->articles, wanted.hash, &tlc::shop::Article::hash);
        if (to == seek->articles.end())
            return false;
        auto& places = shelves_[{wanted.store, to->category}];
        if (!places)
            places = std::make_shared<tlc::shop::ShelfPlaces>();
        seek->places = places;
        seek->read = [this] { return reading_; };
        if (!driver.Start(tlc::pad::Owner::Shop, touch, touch, tlc::shop::Seek::Steps(seek), tlc::shop::SeekLimit))
            return false;
        seek_ = std::move(seek), articles_ = std::move(wanted.articles), since_ = touch, reading_ = {};
        return true;
    }
    bool Going() const { return driver.Running() == tlc::pad::Owner::GoTo; }
    // The page on screen: what only serves another one stops.
    void Page(std::size_t page) {
        using tlc::pad::Owner;
        if ((driver.Running() == Owner::Build && page != std::size_t(tlc::nav::Build)) ||
            (driver.Running() == Owner::Shop && page != std::size_t(tlc::nav::Shop)) ||
            (driver.Running() == Owner::Draw && page != std::size_t(tlc::nav::Draw))) // [DESSIN]
            driver.Stop(tlc::pad::Why::Hidden);
    }
    // Each copy of the game's picture, before Look: the screens only a plan waits for.
    void Read(const std::uint8_t* frame, tlc::pad::Picture& picture) { sight_->Read(frame, picture, driver.Busy()); }

    // Each copy of the game's picture. On the way to a resident, the name in the game's list is read first, by the worker.
    void Look(const std::uint8_t* frame, const tlc::pad::Picture& picture, const std::shared_ptr<const Snapshot>& snap,
              const std::shared_ptr<const tlc::GameArt>& art) {
        Follow();
        if (driver.Running() == tlc::pad::Owner::Shop && seek_ && art) {
            auto bubble = tlc::shop::BubbleOf(frame, seek_->store);
            if (!bubble) {
                reading_ = {};
                seen_ = picture;
                return;
            }
            std::scoped_lock lock{mutex_};
            if (!asked_)
                Ask({{}, picture, snap, art, nullptr, std::move(bubble), articles_});
            return;
        }
        const bool maybe = picture.screen == tlc::Screen::Drawer || picture.screen == tlc::Screen::Unknown;
        auto label = Going() && maybe && snap && snap->island.residents && art ? tlc::mii_list::FindName(frame) : std::nullopt;
        if (!label) {
            seen_ = picture;
            return;
        }
        std::scoped_lock lock{mutex_};
        if (asked_)
            return; // busy with the one before: this copy says nothing
        Ask({std::move(*label), picture, snap, art, journey_, std::nullopt, nullptr});
    }
    // Once a tick, after Look: the key down, for the rules "enforce" of the manifest.
    void Sample(const EdenDsmodHostApi& host, std::int64_t now) {
        std::optional<Answer> answer;
        {
            std::scoped_lock lock{mutex_};
            answer.swap(answer_);
        }
        char line[160];
        Follow();
        if (answer && answer->shop && driver.Running() == tlc::pad::Owner::Shop && answer->picture.sample > seen_.sample) {
            seen_ = answer->picture;
            reading_ = *answer->shop;
        } else if (answer && !answer->shop && answer->journey == journey_ && answer->picture.sample > seen_.sample) {
            seen_ = answer->picture;
            seen_.screen = tlc::Screen::MiiList;
            journey_->look = answer->look, journey_->sample = seen_.sample;
            std::snprintf(line, sizeof line, "TLC list column %d slot %d chosen %d", answer->look.column,
                          answer->look.slot ? int(*answer->look.slot) : -1, int(answer->look.chosen));
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
        }
        now_ = now;
        driver.Step(now, seen_);
        Settle();
        if (!ends_.empty())
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, std::exchange(ends_, {}).c_str());
        if (const auto key = driver.Down()) {
            host.publish_i64(host.userdata, "pad.on", 1);
            host.publish_i64(host.userdata, tlc::pad::NameOf(*key).bind, 1);
        }
    }
    // A plan has ended: said once, with its own journey.
    void Settle() {
        if (const auto& end = driver.Last(); end.serial != ended_) {
            ended_ = end.serial;
            using tlc::pad::Owner, tlc::pad::Why;
            const bool go = end.owner == Owner::GoTo && journey_, shop = end.owner == Owner::Shop && seek_;
            char line[160];
            std::snprintf(line, sizeof line, "TLC pad %s %s arrived=%d looks=%d held=%d shop=%d after %lld ms",
                          go ? "go" : shop ? "shop" : end.owner == Owner::Gesture ? "gesture" : end.owner == Owner::Draw ? "draw" : "build", tlc::pad::WhyName(end.why),
                          int(go && journey_->arrived), go ? journey_->finder.Looks() : 0, int(go && meeting_ && meeting_->held),
                          shop ? int(seek_->result) : -1, static_cast<long long>(end.owner == Owner::Build || end.owner == Owner::Draw ? 0 : (now_ - since_) / 1000));
            ends_ += ends_.empty() ? line : std::string("; ") + line;
            if (go && journey_->arrived)
                places_ = journey_->finder.Known();
            if (go && std::exchange(touring_, false))
                tour_.Ended(journey_->arrived, end.why == Why::Player || end.why == Why::Replaced);
            if (!driver.Busy())
                meeting_.reset(), seek_.reset();
        }
    }
    void Stop() {
        {
            std::scoped_lock lock{mutex_};
            stop_ = true;
        }
        wake_.notify_all();
        if (worker_.joinable())
            worker_.join();
    }

private:
    using Articles = std::shared_ptr<const std::vector<tlc::shop::Article>>;
    struct Asked {
        tlc::mii_list::Label label;
        tlc::pad::Picture picture;
        std::shared_ptr<const Snapshot> snap;
        std::shared_ptr<const tlc::GameArt> art;
        std::shared_ptr<tlc::mii_list::Journey> journey; // only to know it again
        std::optional<tlc::shop::Bubble> bubble;         // in a shop, instead of the label
        Articles articles;
    };
    void Ask(Asked asked) { // under mutex_
        asked_ = std::move(asked);
        if (!worker_.joinable())
            worker_ = std::thread{[this] { Run(); }};
        wake_.notify_all();
    }
    static std::optional<tlc::mii_list::Start> From(const Snapshot& snap, std::size_t resident, const Touched& touch) {
        return CanFind(snap, (*snap.island.residents)[resident]) ? tlc::mii_list::StartOf(touch.seen.screen, touch.going) : std::nullopt;
    }
    std::shared_ptr<tlc::mii_list::Journey> JourneyTo(const Snapshot& snap, std::size_t resident) const {
        std::vector<std::uint32_t> slots;
        for (const auto& r : *snap.island.residents)
            slots.push_back(r.slot);
        return std::make_shared<tlc::mii_list::Journey>(std::move(slots), (*snap.island.residents)[resident].slot, places_);
    }
    bool Begin(std::shared_ptr<tlc::mii_list::Journey> journey, std::shared_ptr<tlc::gestures::Meeting> meeting,
               std::vector<tlc::pad::Step> steps, std::int64_t limit, std::int64_t touch, Aim::What what = Aim::Other) {
        if (!driver.Start(tlc::pad::Owner::GoTo, touch, touch, std::move(steps), limit))
            return false;
        aim_ = {what, journey->target};
        journey_ = std::move(journey), meeting_ = std::move(meeting), since_ = touch;
        return true;
    }
    bool Quick(std::vector<tlc::pad::Step> steps, std::int64_t touch) {
        if (!driver.Start(tlc::pad::Owner::Gesture, touch, touch, std::move(steps)))
            return false;
        since_ = touch;
        return true;
    }
    void Follow() { // which of the two journeys of a meeting is read
        if (meeting_ && Going())
            journey_ = meeting_->Current();
    }
    static std::vector<tlc::gestures::Tour::Person> People(const Snapshot& snap, const std::vector<bool>& talks) {
        std::vector<tlc::gestures::Tour::Person> out;
        const auto& residents = *snap.island.residents;
        for (std::size_t i = 0; i < residents.size(); ++i)
            out.push_back({residents[i].slot, tlc::gestures::MatterOf(residents[i], i < talks.size() && talks[i] && CanFind(snap, residents[i]))});
        return out;
    }
    struct Answer {
        tlc::pad::Picture picture;
        tlc::mii_list::Look look;
        std::shared_ptr<tlc::mii_list::Journey> journey;
        std::optional<tlc::shop::ShopReading> shop;
    };
    void Run() {
#ifdef __linux__
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 10);
#endif
        std::optional<tlc::EditNames> shop_names;
        Articles of;
        std::shared_ptr<const tlc::GameArt> drawn_with;
        std::unique_lock lock{mutex_};
        for (;;) {
            wake_.wait(lock, [this] { return stop_ || asked_; });
            if (stop_)
                return;
            const auto asked = *asked_;
            lock.unlock();
            if (asked.bubble) {
                tlc::shop::ShopReading read{tlc::shop::ShopReading::Name::Strange, asked.bubble->column, asked.bubble->label.hash, 0};
                try {
                    if (of != asked.articles || drawn_with != asked.art || !shop_names) {
                        std::vector<std::string> names;
                        for (const auto& a : *asked.articles)
                            names.push_back(a.name);
                        shop_names.emplace(std::move(names));
                        of = asked.articles, drawn_with = asked.art;
                    }
                    if (const auto i = shop_names->Read(*asked.art, asked.bubble->label, tlc::EditText::Balloon))
                        read.name = tlc::shop::ShopReading::Name::Known, read.hash = (*of)[*i].hash;
                } catch (const std::exception&) { // out of memory: a name we do not know
                }
                lock.lock();
                asked_.reset();
                answer_ = Answer{asked.picture, {}, nullptr, read};
                continue;
            }
            tlc::mii_list::Look look{asked.label.column, std::nullopt, asked.label.chosen};
            try {
                const auto& residents = *asked.snap->island.residents;
                std::vector<std::string> names;
                for (const auto& r : residents)
                    names.push_back(r.name);
                if (const auto who = tlc::mii_list::WhoIs(*asked.art, asked.label, names))
                    look.slot = residents[*who].slot;
            } catch (const std::exception&) { // out of memory: nobody
            }
            lock.lock();
            asked_.reset();
            answer_ = Answer{asked.picture, look, asked.journey, std::nullopt};
        }
    }

    tlc::pad::Picture seen_;
    std::shared_ptr<tlc::mii_list::Journey> journey_; // the last one
    Aim aim_;                                         // what for
    std::int64_t now_ = 0;                            // the last tick
    std::string ends_;                                // for the log, at the next one
    tlc::mii_list::Places places_;                    // learnt from those that arrived
    const tlc::gestures::SightPtr sight_ = std::make_shared<tlc::gestures::Sight>();
    std::shared_ptr<tlc::gestures::Meeting> meeting_;
    tlc::gestures::Tour tour_;
    bool touring_ = false;
    std::shared_ptr<tlc::shop::Seek> seek_;
    Articles articles_;
    tlc::shop::ShopReading reading_; // of seen_
    std::map<std::pair<tlc::shop::Store, std::uint8_t>, std::shared_ptr<tlc::shop::ShelfPlaces>> shelves_;
    std::int64_t since_ = 0;
    std::uint32_t ended_ = 0;
    std::mutex mutex_; // what follows
    std::condition_variable wake_;
    std::thread worker_;
    bool stop_ = false;
    std::optional<Asked> asked_;
    std::optional<Answer> answer_;
};

// [LIGHT] The light of the hour.
class LightBlock {
public:
    // Tick thread: the part of the day, from the clock of the console as the game does. Nothing it cannot
    // place: the light stays.
    void Sample(Clock::time_point now) {
        if (next_ && now < *next_)
            return;
        next_ = now + std::chrono::seconds(1);
        tlc::DayHours hours;
        {
            std::scoped_lock lock{mutex_};
            hours = hours_;
        }
        if (const auto part = hours.PartAt(Minute()))
            part_ = int(*part);
    }
    // Any thread. The light wanted, as a number: 0 is the one the map always had, else 1 + the DayPart.
    int Wanted() const { return failed_ ? 0 : part_ + 1; }
    static std::optional<tlc::DayPart> PartOf(int light) {
        return light > 0 ? std::optional{tlc::DayPart(light - 1)} : std::nullopt;
    }
    // Map worker: that light; `light` becomes 0 when the game's tables cannot be read.
    tlc::Light RunModels(const tlc::CatalogReader& read, int& light) {
        if (!day_ && !failed_) {
            day_ = tlc::Daylight::Load(read);
            failed_ = !day_;
            if (day_) {
                std::scoped_lock lock{mutex_};
                hours_ = day_->Hours();
            }
        }
        if (!day_)
            light = 0;
        const auto part = PartOf(light);
        return part && day_ ? day_->Of(*part) : tlc::Light{};
    }
    void Stop() {}

private:
    static int Minute() {
#ifndef __ANDROID__
        if (const char* clock = std::getenv("TLC_MINUTE")) // tests
            return std::atoi(clock);
#endif
        const std::time_t now = std::time(nullptr);
        std::tm local{};
#ifdef _WIN32
        if (localtime_s(&local, &now) != 0)
            return -1;
#else
        if (!localtime_r(&now, &local))
            return -1;
#endif
        return local.tm_hour * 60 + local.tm_min;
    }
    std::optional<Clock::time_point> next_;
    std::atomic<int> part_{-1}; // a DayPart
    std::atomic<bool> failed_{false};
    std::optional<tlc::Daylight> day_; // map worker only
    std::mutex mutex_;
    tlc::DayHours hours_;
};

// [LIVE] Reads where the residents are in the running game, on a thread of its own: the host lets any thread read the
// guest (mod_module_host.cpp), so the tick only takes what was read. It sleeps while the map is not on screen.
class LiveBlock {
public:
    static constexpr auto Every = std::chrono::milliseconds(66); // ours: 15 times a second
    static constexpr auto ReportEvery = std::chrono::minutes(1);  // of what it costs, for the log

    ~LiveBlock() { Stop(); }
    void Stop() {
        {
            std::scoped_lock lock{mutex_};
            stop_ = true;
        }
        wake_.notify_all();
        if (thread_.joinable())
            thread_.join();
    }
    // Tick thread. `wanted`: the map is on screen. What was read since the last tick goes to `walk`. `room`: the game shows
    // the inside of a house. What its list says there is not where they are on the island (a capture: the one in the room
    // was still outside for it), so everyone has their marker at home, and the readings go to the log only.
    void Sample(const EdenDsmodHostApi& host, const Snapshot& snap, bool wanted, bool room, tlc::living::Walk& walk, Clock::time_point started) {
        if (!layout_ && !refused_) {
            layout_ = tlc::live::LayoutOf(host.build_id);
            refused_ = !layout_ || !host.read_memory || !host.is_mapped || !host.get_heap_begin || !host.get_heap_end;
            if (refused_)
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "TLC live: not a build whose residents can be found, they stay at home");
        }
        if (refused_)
            return;
        if (people_of_ != snap.generation) {
            people_of_ = snap.generation;
            auto people = std::make_shared<std::vector<tlc::live::Who>>();
            for (std::size_t i = 0; snap.island.residents && i < snap.island.residents->size(); ++i)
                people->push_back({(*snap.island.residents)[i].slot, tlc::live::Utf16((*snap.island.residents)[i].name)});
            people_ = std::move(people);
        }
        std::vector<Done> done;
        std::string line;
        {
            std::scoped_lock lock{mutex_};
            host_ = host;
            asked_ = wanted ? people_ : nullptr;
            room_ = room;
            done.swap(done_);
            line.swap(line_);
        }
        if (room)
            walk.Home();
        for (const auto& d : done)
            if (!room && !d.room && d.people == people_)
                walk.Read(*d.people, d.reading, std::chrono::duration_cast<std::chrono::milliseconds>(d.at - started).count());
        if (!line.empty())
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
        if (!wanted)
            return;
        wake_.notify_one();
        if (!thread_.joinable())
            try {
                thread_ = std::thread{[this] { Run(); }};
            } catch (const std::system_error&) {
                refused_ = true;
            }
    }

private:
    using People = std::shared_ptr<const std::vector<tlc::live::Who>>;
    struct Done {
        People people;
        tlc::live::Reading reading;
        Clock::time_point at;
        bool room = false;
    };
    void Run() {
        std::string said;
        std::int64_t spent = 0, worst = 0, count = 0, apart = 0;
        float gap = 0;
        Clock::time_point next{};
        std::unique_lock lock{mutex_};
        for (;;) {
            wake_.wait(lock, [&] { return stop_ || asked_; });
            if (stop_)
                return;
            const auto people = asked_;
            const auto host = host_;
            const bool room = room_;
            lock.unlock();
            const auto start = Clock::now();
            Done done{people, {}, start, room};
            try {
                tlc::live::Memory memory{host.main_base, host.main_size, host.get_heap_begin(host.userdata), host.get_heap_end(host.userdata),
                                         [&](std::uint64_t at, void* out, std::size_t size) {
                                             return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(host, at, out, size);
                                         }};
                done.reading = tlc::live::Read(*layout_, memory, *people);
            } catch (const std::exception&) { // out of memory: unknown
                done.reading = {};
                done.reading.why = "TLC live: out of memory";
            }
            const auto& read = done.reading;
            const std::int64_t us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
            spent += us, worst = std::max(worst, us), ++count;
            std::string now = (read.why ? read.why : "TLC live: right") + read.odd + (room ? "; in a house" : "");
            // Two places that part and meet again ten times a second: said once a minute, then counted.
            if (read.apart && apart++ > 0)
                now = said;
            gap = std::max(gap, read.gap);
            const bool report = start >= next;
            char line[512] = "";
            if (report || now != said) {
                std::snprintf(line, sizeof line, "TLC live: %.300s, %d of %zu outside, %d reads, %zu bytes, %lld us, %lld at most, %lld times, %lld apart by %.1f at most",
                              now.c_str() + std::string_view{"TLC live: "}.size(),
                              read.outside, people->size(), read.reads, read.bytes, static_cast<long long>(spent / count),
                              static_cast<long long>(worst), static_cast<long long>(count), static_cast<long long>(apart), double(gap));
                if (!read.apart)
                    said = now;
                if (report)
                    next = start + ReportEvery, spent = worst = count = 0, apart = read.apart > 0, gap = read.gap;
            }
            lock.lock();
            if (line[0])
                line_ = line; // the last one, when the tick is late
            if (done_.size() < 64) // the tick may have stopped
                done_.push_back(std::move(done));
            wake_.wait_until(lock, start + Every, [&] { return stop_; });
        }
    }

    const tlc::live::Layout* layout_ = nullptr; // tick thread, then constant
    bool refused_ = false;
    std::optional<std::uint32_t> people_of_;
    People people_;
    std::mutex mutex_; // what follows
    std::condition_variable wake_;
    bool stop_ = false;
    EdenDsmodHostApi host_{};
    People asked_; // null: the map is not on screen
    bool room_ = false;
    std::vector<Done> done_;
    std::string line_;
    std::thread thread_;
};

// [LIVE] What the residents have to say, the money, how full they are and what the player owns, as the running game has
// them, between two saves. Save worker, but for Sample: the tick only says where the game is and writes the log.
class DataBlock {
public:
    static constexpr auto Every = std::chrono::milliseconds(350); // ours: seen twice, so shown within a second
    static constexpr int Seldom = 14;                             // one reading in that many has what costs more
    static constexpr int Often = 3;                               // the same for what is owned and built; or when money moves
    static constexpr auto GroundEvery = std::chrono::seconds(3);  // the whole map is drawn again: not at each tree put down
    static constexpr auto ReportEvery = std::chrono::minutes(1);

    // Tick thread.
    void Sample(const EdenDsmodHostApi& host) {
        std::string line;
        {
            std::scoped_lock lock{mutex_};
            host_ = host;
            line.swap(line_);
        }
        if (!line.empty())
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
    }

    // Save worker: what follows.
    void Save(const tlc::Island& island, std::vector<std::uint8_t> player, const tlc::SaveContainer& mii, std::vector<std::uint8_t> mii_file,
              std::vector<std::uint8_t> map_file) {
        ground_ = saved_ground_ = {std::move(map_file), std::move(mii_file)};
        ground_before_.reset(), ground_moved_ = false;
        owned_ = built_ = false, owned_told_.reset();
        ground_least_ = island.objects.size() / 2;
        people_.clear();
        for (const auto& r : island.residents.value_or(std::vector<tlc::Resident>{}))
            people_.push_back({r.slot, tlc::live::Utf16(r.name)});
        meters_ = mii.Words("Relation.Info.DirectionalInfo.Meter");
        saved_ = player;
        follow_.Save(island, std::move(player));
        turn_ = 0;
    }
    bool WantsNames() const { return things_.empty(); }
    void Names(const tlc::Catalog& catalog) {
        std::vector<std::string> goods, styles;
        for (const auto& item : catalog.Items()) {
            if (item.shelf == tlc::Shelf::Goods)
                goods.push_back(item.key), names_.goods.emplace(item.hash, item.key);
            else if (item.shelf == tlc::Shelf::RoomStyle)
                styles.push_back(item.key), names_.styles.emplace(item.hash, item.key);
            else if (item.shelf == tlc::Shelf::Food && item.save_index)
                names_.foods.emplace(item.hash, *item.save_index);
        }
        things_ = tlc::live::ThingFields(goods, styles);
    }
    // True: Follow() has something new for the island.
    bool Read(const tlc::thoughts::Table* troubles) {
        std::optional<EdenDsmodHostApi> host;
        {
            std::scoped_lock lock{mutex_};
            host = host_;
        }
        if (!host || people_.empty())
            return false;
        const auto* layout = tlc::live::DataLayoutOf(host->build_id);
        const auto* places = tlc::live::LayoutOf(host->build_id);
        if (!layout || !places || !host->read_memory || !host->is_mapped || !host->get_heap_begin || !host->get_heap_end)
            return false;
        const auto start = Clock::now();
        const tlc::live::Memory memory{host->main_base, host->main_size, host->get_heap_begin(host->userdata), host->get_heap_end(host->userdata),
                                       [&](std::uint64_t at, void* out, std::size_t size) {
                                           return dsmod_sdk::ReadGuest<dsmod_sdk::MissingIsMapped::Reject>(*host, at, out, size);
                                       }};
        editing_ = tlc::live::ReadEditor(*layout, memory);
        tlc::live::Ask ask;
        const bool seldom = turn_ % Seldom == 0, often = turn_ % Often == 0 || again_;
        ++turn_;
        if (seldom)
            ask.meters = meters_ ? &*meters_ : nullptr;
        if ((seldom || again_) && !owned_) // the store only has what the game last saved
            ask.player = &saved_, ask.things = things_;
        auto reading = tlc::live::ReadData(*layout, *places, memory, store_, people_, ask);
        const bool world = !reading.why_store && (seldom || often || reading.money != money_);
        money_ = reading.money;
        tlc::live::Peek peek{memory};
        if (world)
            ReadThings(peek, *host, reading);
        std::function<bool(std::uint32_t)> known;
        if (troubles)
            known = [&](std::uint32_t id) { return troubles->contains(id); };
        const bool changed = follow_.Take(reading, known);
        again_ = reading.player && *reading.player != follow_.Player(); // the next one says whether it is so
        if (world)
            FollowGround(peek, *host, *layout);
        reading.reads += peek.reads, reading.bytes += peek.bytes;
        if (reading.ties)
            ties_ = *reading.ties;
        Say(reading, std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count(), start);
        return changed;
    }
    const tlc::live::Follow& Followed() const { return follow_; }
    // The map of the game as files of a save: Map.sav, Mii.sav. Once after each change.
    struct Ground {
        std::vector<std::uint8_t> map, mii;
        bool operator==(const Ground&) const = default;
    };
    const Ground* GroundMoved() { return std::exchange(ground_moved_, false) ? &ground_ : nullptr; }
    const std::optional<tlc::live::Editing>& Editor() const { return editing_; } // of the last reading
    // Whether what Follow() has of the things is the game's own, once after each change of that or of them.
    std::optional<bool> OwnedMoved(bool things) {
        if (things || owned_told_ != (owned_ && !why_owned_))
            return *(owned_told_ = owned_ && !why_owned_);
        return std::nullopt;
    }

private:
    // What is owned, as the game has it. Once it was read for this save, the store, which is late, is not asked any more.
    void ReadThings(tlc::live::Peek& peek, const EdenDsmodHostApi& host, tlc::live::DataReading& reading) {
        const auto* world = tlc::live::WorldLayoutOf(host.build_id);
        if (!world || things_.empty())
            return;
        auto now = saved_;
        why_owned_ = tlc::live::ReadOwned(*world, peek, names_, now);
        owned_ |= !why_owned_;
        if (!why_owned_)
            reading.player = std::move(now);
        else if (owned_)
            reading.player.reset();
    }
    // What is built, and who lives where: the save's files with what the game says now; what is built from the island
    // itself, the rest from the store. Two readings must agree, and a map that has lost half of its things is one the game
    // is loading (ours).
    void FollowGround(tlc::live::Peek& peek, const EdenDsmodHostApi& host, const tlc::live::DataLayout& layout) {
        static const auto Map = tlc::live::MapFields(), Home = tlc::live::HomeFields();
        auto now = saved_ground_;
        bool right = store_.Things(peek, Map, now.map) && store_.Things(peek, Home, now.mii);
        if (const auto* world = tlc::live::WorldLayoutOf(host.build_id); right && world) {
            why_built_ = tlc::live::ReadBuilt(*world, layout, peek, now.map);
            right = !why_built_ || !built_; // a house is on screen: what was seen outside stays
            built_ |= !why_built_;
        }
        if (!right || now == ground_) {
            ground_before_.reset();
            return;
        }
        const auto map = tlc::SaveContainer::Parse(now.map);
        if (!map || tlc::DecodeIsland(nullptr, nullptr, &*map).objects.size() < ground_least_)
            return;
        if (ground_before_ != now) {
            ground_before_ = std::move(now), again_ = true;
            return;
        }
        if (Clock::now() < ground_next_)
            return; // it is told again
        ground_next_ = Clock::now() + GroundEvery;
        ground_ = std::move(now), ground_before_.reset();
        ground_moved_ = true, ++ground_changes_;
    }
    // Which of the two sources moves between two saves, and when: no capture told.
    void Say(const tlc::live::DataReading& r, std::int64_t us, Clock::time_point at) {
        const auto talk = follow_.TalkMoved(), full = follow_.FullMoved();
        char text[256];
        const auto why = [](const char* w) { return std::string{w ? w + std::string_view{"TLC data: "}.size() : "right"}; };
        std::snprintf(text, sizeof text, "TLC data: store %s, people %s, %d of %zu; not as saved: to say %d in people %d in store, hunger %d %d, money %d, things %d, ties %d",
                      why(r.why_store).c_str(), why(r.why_people).c_str(), r.known, people_.size(), talk.people,
                      talk.store, full.people, full.store, follow_.MoneyMoved(), follow_.Player() != saved_, ties_);
        std::string now = text;
        if (!r.odd.empty())
            now += ", number/place" + r.odd;
        std::array<int, 4> signs{}; // by HeadSign: an invitation seen in the game proves the name we gave it
        int unread = 0;
        for (const auto& one : r.people)
            one.sign ? ++signs[std::size_t(*one.sign)] : ++unread;
        if (signs[0] != int(r.people.size()))
            now += ", signs " + std::to_string(signs[1]) + '/' + std::to_string(signs[2]) + '/' + std::to_string(signs[3]) + " unread " + std::to_string(unread);
        if (ground_changes_)
            now += ", map " + std::to_string(ground_changes_);
        now += ", owned " + (owned_ || why_owned_ ? why(why_owned_) : std::string{"?"}) + ", built " + (built_ || why_built_ ? why(why_built_) : std::string{"?"});
        if (!editing_ || editing_->open)
            now += editing_ ? ", editor" : ", editor?";
        worst_ = std::max(worst_, us), most_ = std::max(most_, r.bytes);
        if (now == said_ && at < next_)
            return;
        if (at >= next_)
            next_ = at + ReportEvery;
        said_ = now;
        std::snprintf(text, sizeof text, "TLC data: %d reads, %zu bytes at most, %lld us at most", r.reads, most_, static_cast<long long>(worst_));
        worst_ = 0, most_ = 0;
        std::scoped_lock lock{mutex_};
        line_ = now + why(text).insert(0, "; "); // the last one, when the tick is late
    }

    std::mutex mutex_; // host_, line_
    std::optional<EdenDsmodHostApi> host_;
    std::string line_;
    std::vector<tlc::live::Who> people_;
    std::vector<std::uint8_t> saved_;
    Ground saved_ground_, ground_;         // of the save; as shown
    std::optional<Ground> ground_before_;  // read once
    bool ground_moved_ = false;
    std::size_t ground_least_ = 0;
    int ground_changes_ = 0;               // for the log
    std::optional<std::vector<std::uint32_t>> meters_;
    std::vector<std::uint32_t> things_; // empty: the game's tables are not read yet
    tlc::live::ThingNames names_;       // the same
    bool owned_ = false, built_ = false; // read in the game itself since that save
    const char *why_owned_ = nullptr, *why_built_ = nullptr; // of the last reading
    std::optional<bool> owned_told_;
    std::optional<std::uint32_t> money_; // of the last reading
    Clock::time_point ground_next_{};
    tlc::live::Store store_;
    tlc::live::Follow follow_;
    std::optional<tlc::live::Editing> editing_;
    std::uint32_t turn_ = 0;
    bool again_ = false;
    int ties_ = 0;
    std::string said_;
    std::int64_t worst_ = 0;
    std::size_t most_ = 0;
    Clock::time_point next_{};
};

// [WALK] The residents who walk on the map: their pictures and where they are. What the player does with them
// (VisitResident and what follows) is in Companion, whose pages and cards it needs.
class WalkBlock {
public:
    // Map worker: who walks on this ground, and their pictures in this light; null when nobody can.
    std::shared_ptr<const tlc::living::Cast> RunModels(const Snapshot& snap, const tlc::Catalog& catalog,
                                                       const tlc::CatalogReader& read, const tlc::AstcDecoder& astc, int light,
                                                       const std::atomic<bool>& stop) {
        std::vector<std::uint32_t> outside; // [LIVE]
        {
            std::scoped_lock lock{mutex_};
            outside = outside_;
        }
        std::vector<tlc::living::Candidate> all;
        for (std::size_t i = 0; snap.island.residents && i < snap.island.residents->size(); ++i) {
            const auto& r = (*snap.island.residents)[i];
            const auto* face = i < snap.portraits.size() ? snap.portraits[i].get() : nullptr;
            all.push_back({&r, face ? &face->picture : nullptr, i < snap.looks.size() ? snap.looks[i] : 0, std::ranges::find(outside, r.slot) != outside.end()});
        }
        Digest island;
        island << snap.island.name.value_or("");
        return casting_.Make(island.Value(), all, catalog, read, astc,
                             tlc::living::TintOf(LightBlock::PartOf(light)), stop);
    }
    int Drawn() const { return casting_.Drawn(); } // map worker
    void Offer(std::shared_ptr<const tlc::living::Cast> cast) {
        std::scoped_lock lock{mutex_};
        offered_ = std::move(cast);
    }
    bool Walking() const { return walking_; } // any thread
    // Tick thread.
    void Sample(std::int64_t now_ms) {
        std::shared_ptr<const tlc::living::Cast> cast;
        {
            std::scoped_lock lock{mutex_};
            cast = std::exchange(offered_, nullptr);
        }
        if (cast)
            walk.Offer(std::move(cast));
        walk.Step(now_ms, std::chrono::milliseconds(PictureSettle).count());
        walking_ = walk.On() != nullptr;
        missing_ = walk.Missing(); // [LIVE]
        std::scoped_lock lock{mutex_};
        outside_ = walk.Outside();
    }
    // [LIVE] Tick thread: who is outside without a figure.
    const std::vector<std::uint32_t>& Missing() const { return missing_; }
    void Stop() { live.Stop(); }

    LiveBlock live; // [LIVE]

    tlc::living::Walk walk; // tick thread, but for what its header says

private:
    tlc::living::Casting casting_; // map worker
    std::atomic<bool> walking_{false};
    std::vector<std::uint32_t> missing_;
    std::mutex mutex_;
    std::shared_ptr<const tlc::living::Cast> offered_;
    std::vector<std::uint32_t> outside_; // mutex_
};

class Companion {
public:
    ~Companion() {
        sound_.Stop(); // [SOUND]
        seen_residents_.Stop(); // [SEEN]
        go_.Stop(); // [GO] the host lets the keys go by itself
        light_.Stop(); // [LIGHT]
        walk_.Stop(); // [WALK]
        {
            std::scoped_lock lock{mutex_};
            stop_ = true;
            map_stop_ = true;
        }
        wake_.notify_all();
        map_wake_.notify_all();
        if (map_worker_.joinable())
            map_worker_.join();
        if (worker_.joinable())
            worker_.join();
        for (std::size_t i = 0; i < kit_work_.size(); ++i) // what a page still wanted to write: nobody else will
            if (kit_work_[i] && !folder_.empty())
                WorkKit(i);
    }

    void Configure(const EdenDsmodHostSaveApi& api) {
        if (api.version == EDEN_DSMOD_SAVE_EXT_VERSION && api.abi_hash == EDEN_DSMOD_SAVE_EXT_HASH)
            save_ = api;
    }

    void Configure(const EdenDsmodHostTextureApi& api) {
        if (api.version == EDEN_DSMOD_TEXTURE_EXT_VERSION && api.abi_hash == EDEN_DSMOD_TEXTURE_EXT_HASH &&
            api.request && api.poll && api.cancel) {
            textures_ = api;
            frame_.resize(tlc::FrameBytes); // now rather than while the game runs
            list_frame_.resize(tlc::FrameBytes);
        }
    }

    void Sample(const EdenDsmodHostApi& host) {
        tick_at_ = Clock::now();
        moving_ = false; // until a publisher says otherwise (Moving)
        if (save_.read_save_file && !worker_.joinable() && ticks_++ % ProbeEveryTicks == 0) {
            // The host opens the save directory on the first call: do it here, not on our thread.
            if (save_.read_save_file(save_.userdata, "Player.sav", 0, nullptr, 0) != 0)
                worker_ = std::thread{[this] { Run(); }};
        }
        data_.Sample(host); // [LIVE]
        const auto snap = Current();
        tick_lang_ = snap ? snap->lang : tlc::DefaultLang; // [LANG] one for the whole tick: a save may come during it
        language_.Sample(host, tick_lang_);
        if (textures_.request)
            Look(host);
        go_.Page(page_.value_or(tab_)); // [GO]
        go_.Sample(host, Us(tick_at_));
        FollowPage(host);
        if (host.get_f64) { // the map's view as drawn, one tick behind; NaN while the host has none
            static const std::array<std::string, 3> names{std::string("@view_zoom:") + MapWidget,
                                                          std::string("@view_pan_x:") + MapWidget,
                                                          std::string("@view_pan_y:") + MapWidget};
            for (std::size_t i = 0; i < names.size(); ++i)
                map_view_[i] = host.get_f64(host.userdata, names[i].c_str(), std::nan(""));
        }
        light_.Sample(tick_at_); // [LIGHT]
        Publish(host, snap);
        AskSounds(); // [SOUND]
        sound_.Sample(host); // [SOUND]
        seen_residents_.Sample(host, snap.get(), // [SEEN]
                               {tlc::motion::FrameAt(Us(wave_stopped_at_.value_or(tick_at_) - wave_stopped_)), shop_.Now(),
                                Shown(ResidentsPage) || Shown(RelationsPage) ? content_ : std::uint8_t(0),
                                snap && wave_art_ ? IndexOf(*snap, selected_) : SIZE_MAX, sheet_fx_});
        PublishBeat(host); // last: it knows everything that moves
    }

    // A tap on the island's map, at (x, y) in the widget ("$tap"): the sheet of the resident whose
    // house or marker is there, else the card of the thing there. Refused elsewhere, and while the host has not told us the view.
    bool MapTap(std::int64_t packed) {
        map_resident_ = false;
        const auto snap = Current();
        const auto [zoom, pan_x, pan_y] = map_view_;
        if (const auto done = WalkTap(packed, snap.get())) // [WALK] a resident there, or a card to close
            return *done;
        if (!snap || !snap->island.residents || !std::isfinite(zoom) || !std::isfinite(pan_x) ||
            !std::isfinite(pan_y) || zoom < 1) {
            return false;
        }
        if (map_shown_ != snap->ground_of) // the map of the previous save is still drawn there
            return false;
        const auto x = double(std::int32_t(std::uint64_t(packed) >> 32)), y = double(std::int32_t(packed));
        if (x < 0 || y < 0 || x >= MapWidgetWidth || y >= MapWidgetHeight)
            return false;
        // As the host draws a pan_zoom picture (mod_ui.cpp): its window starts at pan / widget size.
        const double left = std::clamp(pan_x, 0.0, MapWidgetWidth * (1 - 1 / zoom));
        const double top = std::clamp(pan_y, 0.0, MapWidgetHeight * (1 - 1 / zoom));
        const double u = (left + x / zoom) / MapWidgetWidth, v = (top + y / zoom) / MapWidgetHeight;
        // E: a house first (its resident's sheet), else the card of the object placed there. The
        // footprints are in the game's tables: never wait for them here (try_lock), they are read
        // by the asset worker; until then a tap off the houses does nothing.
        std::shared_ptr<const tlc::Catalog> catalog;
        if (std::unique_lock loading{catalog_mutex_, std::try_to_lock}; loading.owns_lock())
            catalog = catalog_;
        // A finger beside a thing still takes it: 12 px of the screen, never more than a cell (ours: the
        // taps refused on the Thor were 1 to 9 px outside a building).
        const double reach = std::min(1.0, 12 * tlc::MapWidth / (MapWidgetWidth * zoom));
        const auto at_x = float(u * tlc::MapWidth), at_y = float(tlc::MapRow(v));
        // What the models show there, once their map is the one on screen: a roof, the head of a palm.
        const auto ground = GroundOnScreen(*snap);
        const auto seen = ground ? ground->ObjectSeen(at_x, at_y) : std::nullopt;
        const auto hit = tlc::WhatIsAt(snap->island, catalog.get(), at_x, at_y, float(reach), seen, ground != nullptr,
                                       Away(snap->island, walk_.walk.Out(walk_.walk.OnNumber()))); // [WALK]
        if (hit.resident)
            return map_resident_ = Goto(std::int64_t(*hit.resident));
        if (!hit.object)
            return NearTap(packed, *snap); // [WALK]
        char key[48];
        const auto& thing = (*snap->island.placed)[*hit.object];
        const int length = std::snprintf(key, sizeof key, "%s%08x", PlaceKey, unsigned(thing.actor));
        if (thing.creation) // what the player made: each has its own picture and name
            std::snprintf(key + length, sizeof key - std::size_t(length), "-%08x", unsigned(thing.creation));
        place_ = key + EpochTag();
        return true;
    }

    // Runs serialized with Sample(). Shows a resident's house on the island's page: the small map of
    // the sheet on screen.
    bool LocateHome() {
        const auto snap = Current();
        const auto index = snap && residents_page_ && !pressed_at_ ? IndexOf(*snap, selected_) : SIZE_MAX;
        if (index == SIZE_MAX || !(*snap->island.residents)[index].house)
            return false;
        Locate(*(*snap->island.residents)[index].house);
        return true;
    }
    // The thing of the card on screen, where it stands; one of several, then the next at each tap.
    bool LocateItem() {
        const auto snap = Current();
        const auto actor = item_card_ && item_shown_ == item_card_key_ ? ItemActor() : 0;
        const auto copies = snap && actor ? tlc::CopiesOf(snap->island, actor) : std::vector<std::size_t>{};
        if (copies.empty())
            return false;
        Locate((*snap->island.placed)[copies[located_[actor]++ % copies.size()]].cell);
        return true;
    }

    // The actor of a PlaceKey, 0 without one.
    static std::uint32_t PlaceActor(const std::string& key) {
        return key.starts_with(PlaceKey) ? std::uint32_t(std::strtoul(key.c_str() + std::strlen(PlaceKey), nullptr, 16)) : 0;
    }

    // E: the veil over the card of a placed object closes it.
    bool PlaceClose() {
        const bool open = place_ || place_card_.Live();
        place_.reset();
        place_card_.Leave(Us(StartAt()), tlc::motion::CardAlpha);
        return open;
    }

    // E, asset worker only: the card of the object named by a PlaceKey, in the game's words.
    std::optional<tlc::Picture> DrawPlace(const EdenDsmodHostApi& host, const tlc::GameArt& art, const Snapshot& snap,
                                          const std::string& name) {
        auto hex = std::string_view{name}.substr(std::strlen(PlaceKey));
        std::uint32_t creation = 0;
        if (hex.size() == 17 && hex[8] == '-') {
            creation = std::uint32_t(std::strtoul(std::string{hex.substr(9)}.c_str(), nullptr, 16));
            hex = hex.substr(0, 8);
        }
        if (hex.size() != 8 || hex.find_first_not_of("0123456789abcdef") != std::string_view::npos)
            return std::nullopt;
        const auto actor = std::uint32_t(std::strtoul(std::string{hex}.c_str(), nullptr, 16));
        const auto catalog = CatalogFor(host, snap.lang);
        auto facts = catalog ? tlc::PlaceOf(*catalog, actor) : std::nullopt;
        if (!facts)
            return std::nullopt;
        const auto* made = snap.island.creations ? snap.island.creations->Find(creation) : nullptr;
        if (made && !facts->name && !made->name.empty())
            facts->name = made->name;
        const tlc::IconSource icons = [&](const std::string& path, int side) -> std::shared_ptr<const tlc::Picture> {
            const auto astc = HostAstc();
            const auto* thing = catalog->Find(tlc::Shelf::MapObject, actor);
            if (made && thing && astc.decode)
                if (const auto cover = tlc::CreationCover(*made, 256))
                    if (auto pic = tlc::ObjectPicture(*thing, *catalog, [&](const std::string& p) { return ReadGame(host, p); },
                                                      astc, side, &*cover))
                        return std::make_shared<const tlc::Picture>(std::move(*pic));
            return Icon(host, path, side);
        };
        return art.PlaceCard(facts->name, facts->caption, facts->icon, icons);
    }

    // Tick thread: the end of a card's key, taken when it is asked for. The host drops its oldest pictures
    // without telling us: within one epoch, what was delivered is still there (see View).
    std::string EpochTag() const {
        std::scoped_lock lock{mutex_};
        const auto lang = snapshot_ ? snapshot_->lang : tlc::DefaultLang; // most of these cards have words
        return "#" + std::to_string(int(lang)) + "." + std::to_string(sent_bytes_ / EpochBytes);
    }
    // For cards drawn in advance: the tag they were asked with, until this one was sent an epoch ago.
    void Renew(std::string& tag, const std::string& key) const {
        {
            std::scoped_lock lock{mutex_};
            const auto it = delivered_.find(key + tag);
            if (!tag.empty() && (it == delivered_.end() || sent_bytes_ - it->second.bytes < EpochBytes))
                return;
        }
        tag = EpochTag();
    }

    // Tick thread: the host has had the picture long enough to draw it.
    bool CardHere(const std::string& key) const {
        std::scoped_lock lock{mutex_};
        const auto it = delivered_.find(key);
        return it != delivered_.end() && Clock::now() - it->second.time >= PictureSettle;
    }

    // Tick thread, while publishing: a card that was leaving comes back from what the last tick showed.
    void Return(tlc::motion::Card& card, const tlc::motion::Pace& alpha) const {
        card.Enter(Us(tick_at_) - tlc::motion::FrameStart(1), alpha);
    }

    // Tick thread: the map of models on screen, if it is that of this ground (its key: MapKey).
    std::shared_ptr<const tlc::MapGround> GroundOnScreen(const Snapshot& snap) const {
        std::scoped_lock lock{mutex_};
        if (!models_ || models_of_ != snap.ground)
            return nullptr;
        if (!models_key_.starts_with(MapKey(snap.terrain, models_number_)))
            return nullptr;
        const auto it = delivered_.find(models_key_);
        return it != delivered_.end() && Clock::now() - it->second.time >= PictureSettle ? models_ : nullptr;
    }

    // The island's page opens on a cell, once it has turned (PublishHome).
    void Locate(const tlc::Position& cell) {
        EndVisit(); // [WALK]
        home_next_ = tlc::ViewOf(cell, LocateZoom);
        StartTab(0);
    }
    // The outdoor object the card on screen shows, 0 for any other thing.
    std::uint32_t ItemActor() const {
        if (!item_card_stock_)
            return 0;
        const auto it = item_card_stock_->items.find(item_shown_);
        return it == item_card_stock_->items.end() ? 0 : it->second.actor;
    }

    // Tick thread: where the map opens (view_*_bind), on the houses until something was looked for. The
    // host jumps to a home when "map.reset" changes, on the page shown only, so both change there. That
    // home then stays: the host follows a new one when the view has not been moved, and a save would
    // take the player away from what they look at.
    void PublishHome(const EdenDsmodHostApi& host, const Snapshot& snap) {
        if (home_island_ != snap.island.name) {
            home_island_ = snap.island.name;
            home_.reset();
            home_next_.reset();
            located_.clear();
            EndVisit(); // [WALK]
            walk_.walk.Clear();
        }
        if ((tab_switch_ ? tab_switch_->to : tab_) != 0)
            home_next_.reset(); // the player went elsewhere
        if (home_next_ && page_.value_or(tab_) == 0) {
            home_ = std::exchange(home_next_, std::nullopt);
            ++home_resets_;
        }
        if (const auto window = StepVisit(snap)) { // [WALK]
            home_ = window->Home();
            ++home_resets_;
        }
        if (!host.publish_f64)
            return;
        if (const auto& home = home_ ? home_ : snap.map_home) {
            host.publish_f64(host.userdata, "map.zoom", (*home)[0]);
            host.publish_f64(host.userdata, "map.cx", (*home)[1]);
            host.publish_f64(host.userdata, "map.cy", (*home)[2]);
        }
        host.publish_i64(host.userdata, "map.reset", home_resets_);
    }

    // ---- [WALK] The residents who walk on the map, and the visit to one of them ----

    bool IleAsked() const { return (tab_switch_ ? tab_switch_->to : tab_) == 0; }
    // What the host shows of the map, one tick ago; nullopt while it has not said.
    std::optional<tlc::living::Window> MapWindow() const {
        const auto [zoom, x, y] = map_view_;
        if (!std::isfinite(zoom) || !std::isfinite(x) || !std::isfinite(y) || zoom < 1)
            return std::nullopt;
        return tlc::living::Window{zoom, x, y}.Kept();
    }
    // Over, at once and without a word to the map.
    void EndVisit() {
        visit_.Stay();
        mii_card_.Leave(Us(tick_at_), tlc::motion::CardAlpha);
        from_map_.reset();
    }
    // Where the map shows a resident, in cells: their feet when they are out, else their house, under its marker.
    struct MiiSpot {
        float x, y;
        bool home;
    };
    std::optional<MiiSpot> WhereIs(const Snapshot& snap, std::size_t index) {
        const auto& r = (*snap.island.residents)[index];
        if (const auto* s = walk_.walk.Find(r.slot))
            return MiiSpot{s->x, s->y, false};
        if (!walk_.walk.On() || !r.house)
            return std::nullopt;
        return MiiSpot{float(r.house->x) + 0.5f, float(r.house->y) + 0.5f, true};
    }
    // Whom a tap on the living map touches: a figure, the marker of a home or its bubble; the nearest of them. The
    // house itself is not there: it opens the whole sheet (MapTap).
    std::optional<std::uint32_t> ResidentAt(const Snapshot& snap, const tlc::living::Window& window, int x, int y) {
        const auto walker = walk_.walk.At(window, x, y);
        if (!walk_.walk.On() || map_shown_ != snap.ground_of)
            return walker;
        const auto& homes = Homes(snap);
        std::vector<bool> bubbles(homes.size());
        for (std::size_t i = 0; i < homes.size(); ++i)
            bubbles[i] = seen_residents_.Over(i).has_value();
        const auto home = tlc::living::HomeAt(window, homes, bubbles, x, y, HomeReach);
        if (!home)
            return walker;
        if (const auto* s = walker ? walk_.walk.Find(*walker) : nullptr;
            s && std::hypot(window.X(s->x * tlc::living::CellPx) - x,
                            window.Y(tlc::living::Down(s->y - tlc::living::FigureCells / 2 / tlc::MapSquash)) - y) <= home->away)
            return walker;
        return (*snap.island.residents)[home->resident].slot;
    }
    static constexpr double HomeReach = 8; // pixels of the screen around a marker (ours)
    // A tap on the map: the resident who is there first; beside, the open card closes and the map goes back.
    // nullopt: neither.
    std::optional<bool> WalkTap(std::int64_t packed, const Snapshot* snap) {
        const auto window = MapWindow();
        if (!snap || !window || !IleAsked())
            return std::nullopt;
        const auto who = ResidentAt(*snap, *window, std::int32_t(std::uint64_t(packed) >> 32), std::int32_t(packed));
        const auto index = who ? IndexOf(*snap, who) : SIZE_MAX;
        if (who && who == visit_.Slot()) // the player is with them already: the game goes there, or back there
            return index != SIZE_MAX && GoTo(*snap, index);
        return Visit(*snap, *window, index);
    }
    // Nothing under the finger: whoever walks a little further, the nearest. Not while a card is open, which that closes.
    bool NearTap(std::int64_t packed, const Snapshot& snap) {
        const auto window = MapWindow();
        const auto who = window && IleAsked() && !visit_.On()
                             ? walk_.walk.At(*window, std::int32_t(std::uint64_t(packed) >> 32), std::int32_t(packed), tlc::WideTouchPx)
                             : std::nullopt;
        const auto index = who ? IndexOf(snap, who) : SIZE_MAX;
        return index != SIZE_MAX && Visit(snap, *window, index).value_or(false);
    }
    std::optional<bool> Visit(const Snapshot& snap, const tlc::living::Window& window, std::size_t index) {
        const auto who = index == SIZE_MAX ? std::nullopt : std::optional{(*snap.island.residents)[index].slot};
        const auto spot = index == SIZE_MAX ? std::nullopt : WhereIs(snap, index);
        const auto now = Us(StartAt());
        if (!spot) {
            if (!visit_.On())
                return std::nullopt;
            visit_.Back(window, now);
            mii_card_.Leave(now, tlc::motion::CardAlpha);
            outcome_ = tlc::Outcome::Closed;
            return true;
        }
        if constexpr (tlc::living::OnTouch == tlc::living::Opens::Sheet) {
            map_resident_ = Goto(std::int64_t(index));
        } else {
            visit_home_ = spot->home;
            visit_at_ = {spot->x, spot->y}; // [LIVE]
            visit_.To(*who, spot->x, spot->y, window, now);
            place_.reset(); // the card of a building that was on its way: the last tap wins
            place_card_.Leave(now, tlc::motion::CardAlpha);
            mii_card_.Leave(now, tlc::motion::CardAlpha); // of the one before
            mii_tag_ = EpochTag();
            map_resident_ = Select(std::int64_t(index)); // the whole sheet is made ready meanwhile
        }
        GoTo(snap, index); // [GO] and the game goes there too, when it can
        outcome_ = tlc::Outcome::Moved; // ResidentTouchedSound
        return map_resident_;
    }
    // [GO] The game goes to that resident: only right after a touch, and only from where its list opens.
    bool GoTo(const Snapshot& snap, std::size_t index) {
        return textures_.request && go_.Start(snap, index, Touched());
    }
    GoBlock::Touched Touched() const { return {context_.seen, was_going_, Us(Clock::now()), followed_}; }
    std::vector<bool> Talkers() const { // by place in the save
        std::vector<bool> out;
        for (std::size_t i = 0; i < MaxResidents; ++i)
            out.push_back(seen_residents_.Over(i).has_value());
        if (const auto snap = Current(); snap && snap->island.residents) // and those over whom the game blinks its strokes
            for (std::size_t i = 0; i < std::min(MaxResidents, snap->island.residents->size()); ++i)
                out[i] = out[i] || (*snap->island.residents)[i].sign != tlc::HeadSign::None;
        return out;
    }
    // [GO] The button of the bubbles.
    bool TourNext() {
        const auto snap = Current();
        return snap && snap->island.residents && textures_.request && go_.Next(*snap, Talkers(), Touched());
    }
    // [GO] The card of a pair: the other one is taken in hand, to be brought to the one of the middle.
    bool PairMeet() {
        const auto snap = Current();
        if (!snap || !textures_.request || !pair_ || !focus_ || !card_.Live() || card_slot_ != *pair_)
            return false;
        const auto first = IndexOf(*snap, *pair_), second = IndexOf(*snap, *focus_);
        return first != SIZE_MAX && second != SIZE_MAX && go_.Meet(*snap, first, second, Touched());
    }
    // [GO] On the sheet: the game's list of what to give them. Foods from their stomach, clothes from the button.
    bool SheetGive(std::int64_t gift) {
        const auto snap = Current();
        const auto index = snap && !pressed_at_ && residents_page_ ? IndexOf(*snap, selected_) : SIZE_MAX;
        return index != SIZE_MAX && gift >= 0 && gift <= 1 && textures_.request && go_.Give(*snap, index, tlc::gestures::Gift(gift), Touched());
    }
    // [BUILD] The page, and the game's own editor above when it can be opened from where it is.
    bool OpenBuild() {
        if (!OpenPage(tlc::nav::Build))
            return false;
        if (textures_.request)
            go_.Open(tlc::gestures::Line::Builder, Touched());
        return true;
    }
    // [GO] The round button of the small card, or of the sheet on screen.
    bool MiiGo() {
        const auto snap = Current();
        const bool card = IleAsked() && mii_card_.Live();
        const auto index = !snap || pressed_at_ ? SIZE_MAX : card ? IndexOf(*snap, visit_.Slot()) : residents_page_ ? IndexOf(*snap, selected_) : SIZE_MAX;
        return index != SIZE_MAX && GoTo(*snap, index);
    }
    // The button of the small card: the whole sheet, whose own button comes back here.
    bool MiiSheet() {
        const auto snap = Current();
        const auto index = snap && mii_card_.Live() ? IndexOf(*snap, visit_.Slot()) : SIZE_MAX;
        if (index == SIZE_MAX || !IleAsked() || !Goto(std::int64_t(index)))
            return false;
        from_map_ = visit_.Slot();
        return true;
    }
    // The sheet on screen, or on its way, was opened from the map, which waits as it was.
    bool FromMap() const { return from_map_ && (wanted_ ? wanted_ : selected_) == from_map_; }

    // Tick thread, in PublishHome: where the map must be at this tick. Keeps `window_`, what it will show.
    std::optional<tlc::living::Window> StepVisit(const Snapshot& snap) {
        const auto now = Us(tick_at_);
        const bool here = page_.value_or(tab_) == 0, asked = IleAsked();
        window_ = MapWindow();
        const auto index = visit_.On() ? IndexOf(snap, visit_.Slot()) : SIZE_MAX;
        const auto spot = index == SIZE_MAX ? std::nullopt : WhereIs(snap, index);
        // [LIVE] They went in, came out or walked on: the map follows.
        if (spot && visit_.Arrived() && window_ && here && asked) {
            const double away = std::hypot(window_->X(spot->x * tlc::living::CellPx) - (visit_.Right() ? tlc::living::Width - tlc::living::ArriveX : tlc::living::ArriveX),
                                           window_->Y(tlc::living::Down(spot->y)) - tlc::living::ArriveY);
            if (spot->home != visit_home_ || (away > FollowBeyond && std::hypot(spot->x - visit_at_.first, spot->y - visit_at_.second) > 1)) {
                visit_at_ = {spot->x, spot->y};
                visit_.Follow(spot->x, spot->y, *window_, now);
            }
        }
        if (spot)
            visit_home_ = spot->home;
        if (visit_.On() && !spot) { // gone
            if (window_)
                visit_.Back(*window_, now);
            else
                visit_.Stay();
            from_map_.reset();
        }
        if (here && asked)
            from_map_.reset();
        if (!asked && !FromMap() && (visit_.On() || visit_.Gliding())) { // the player went elsewhere
            visit_.Leave();
            mii_card_.Leave(now, tlc::motion::CardAlpha);
            from_map_.reset();
        }
        if (!here)
            visit_.Hidden();
        if (!here || !asked)
            return std::nullopt;
        const auto to = visit_.Step(window_, now);
        if (to)
            window_ = to;
        if (visit_.Dragged()) {
            if (go_.Going()) // [GO] the finger took the map elsewhere
                go_.Stopped();
            EndVisit();
            return std::nullopt;
        }
        Moving(visit_.Gliding());
        return to;
    }

    // Tick thread, after PublishHome: the figures, their balloons and the small card, on the island's page only.
    void PublishWalk(const EdenDsmodHostApi& host, const Snapshot& snap) {
        using namespace tlc::motion;
        namespace living = tlc::living;
        void* u = host.userdata;
        auto& walk = walk_.walk;
        const auto now = Us(tick_at_);
        const bool here = page_.value_or(tab_) == 0;
        if (here && !walk_here_)
            walk.Again(), walk_since_ = tick_at_;
        walk_here_ = here;
        mii_card_.Step(now, CardAlpha);
        if (!here) {
            host.publish_i64(u, "walk.count", 0);
            return;
        }
        struct Names {
            std::array<std::array<std::string, 3>, tlc::MaxWalkers> figure;           // what, x, y
            std::array<std::array<std::string, 5>, living::MaxBubbles> bubble;        // and its size, its opacity
            std::array<std::string, WalkAhead> ahead;
        };
        static const Names names = [] {
            Names out;
            for (std::size_t i = 0; i < tlc::MaxWalkers; ++i)
                for (std::size_t k = 0; k < 3; ++k) {
                    const auto tail = std::to_string(i) + std::array{".src", ".x", ".y"}[k];
                    out.figure[i][k] = "walk" + tail;
                }
            for (std::size_t i = 0; i < out.bubble.size(); ++i)
                for (std::size_t k = 0; k < 5; ++k)
                    out.bubble[i][k] = "bubble" + std::to_string(i) + std::array{".src", ".x", ".y", ".s", ".fx"}[k];
            for (std::size_t i = 0; i < out.ahead.size(); ++i)
                out.ahead[i] = "walk.a" + std::to_string(i);
            return out;
        }();
        walk.Advance(now / 1000); // [LIVE] where the game has them

        if (const auto& kinds = seen_residents_.Kinds(); kinds != bubble_kinds_) {
            bubble_kinds_ = kinds;
            bubble_keys_.clear();
            for (std::size_t k = 0; k < kinds.size(); ++k)
                for (int d = 0; kinds[k] && d < tlc::thoughts::Drawings; ++d)
                    bubble_keys_.push_back(tlc::thoughts::KeyOf(tlc::thoughts::Kind(k), d, living::BubbleSide));
            signs_asked_ = {};
        }
        static const std::vector<tlc::Resident> nobody;
        const auto& residents = snap.island.residents ? *snap.island.residents : nobody;
        for (const auto& r : residents) // once met, they stay ready
            if (r.sign != tlc::HeadSign::None && !std::exchange(signs_asked_[std::size_t(r.sign)], true))
                for (int d = 0; d < tlc::signs::Drawings; ++d)
                    bubble_keys_.push_back(tlc::signs::KeyOf(r.sign, d));
        walk_ahead_.clear();
        // What comes in pushes out what the host has drawn least recently. While a page is on its way or a picture has just
        // been made, all of theirs are drawn each time.
        const bool crowded = !walk.Ready() || kit_next_ || wave_.Active() || wave_quiet_ < CrowdedTicks;
        walk.Ahead(walk_ahead_, crowded ? WalkAhead : tlc::living::Walk::FewAhead, bubble_keys_);
        if (!walk.Ready())
            walk_since_ = tick_at_; // the bubbles after their pictures
        for (std::size_t i = 0; i < walk_ahead_.size(); ++i)
            host.publish_text(u, names.ahead[i].c_str(), walk_ahead_[i].c_str());
        host.publish_i64(u, "walk.ahead", std::int64_t(walk_ahead_.size()));

        if (window_)
            walk.Figures(*window_, walk_shown_);
        else
            walk_shown_.clear();
        for (std::size_t i = 0; i < walk_shown_.size() && i < tlc::MaxWalkers; ++i) {
            const auto& s = walk_shown_[i];
            host.publish_text(u, names.figure[i][0].c_str(), s.key.c_str());
            host.publish_i64(u, names.figure[i][1].c_str(), s.x);
            host.publish_i64(u, names.figure[i][2].c_str(), s.y);
        }
        // [SEEN] The thought bubbles, beside the marker of their home: who has one is there, as in the game. In a
        // shared one, the first who has something to say. One that just came waits for its marker, not over a figure.
        // The figures first: the host may have to ask for their pictures again when the page comes back.
        std::size_t bubbles = 0;
        const int late = FramesSince(*walk_since_) - BubblesAfter;
        Moving(late > 0 && late < tlc::fx::Frames(tlc::fx::TabIn));
        const int lift = tlc::thoughts::Lift(seen_residents_.Frame());
        const auto bubble = [&](const tlc::thoughts::Shown& over, std::pair<int, int> at) {
            const auto& name = names.bubble[bubbles++];
            host.publish_text(u, name[0].c_str(), tlc::thoughts::KeyOf(over.kind, seen_residents_.Drawing(), living::BubbleSide).c_str());
            host.publish_i64(u, name[1].c_str(), at.first - living::BubbleSide / 2);
            host.publish_i64(u, name[2].c_str(), at.second - living::BubbleSide / 2);
            host.publish_i64(u, name[3].c_str(), std::int64_t(living::Walk::BubbleScale(window_->zoom)) * over.scale / 1000);
            PublishAlpha(host, name[4].c_str(), tlc::fx::Mul(tlc::fx::At(tlc::fx::TabIn, late), std::uint8_t(over.alpha)));
        };
        const auto blinks = [&](std::size_t i) { return i < residents.size() && residents[i].sign != tlc::HeadSign::None; }; // instead of it
        if (window_ && map_shown_) {
            const auto& homes = Homes(snap);
            bubble_homes_.clear();
            for (std::size_t i = 0; i < homes.size() && bubbles < names.bubble.size(); ++i) {
                const auto over = homes[i] ? seen_residents_.Over(i) : std::nullopt;
                if (!over || blinks(i) || !BubbleHere(over->kind) || std::ranges::find(bubble_homes_, std::pair{homes[i]->x, homes[i]->y}) != bubble_homes_.end())
                    continue;
                bubble_homes_.emplace_back(homes[i]->x, homes[i]->y);
                if (const auto at = living::Walk::BubbleAt(*window_, *homes[i], lift))
                    bubble(*over, *at);
            }
        }
        // [LIVE] Who is outside with something to say: over their head, not over a house where they are not.
        for (std::size_t i = 0; window_ && snap.island.residents && i < snap.island.residents->size() && bubbles < names.bubble.size(); ++i) {
            const auto* s = walk.Find((*snap.island.residents)[i].slot);
            const auto over = s ? seen_residents_.Over(i) : std::nullopt;
            if (!over || blinks(i) || !BubbleHere(over->kind))
                continue;
            if (const auto at = living::Walk::BubbleAt(*window_, living::HeadOf(*s), lift))
                bubble(*over, *at);
        }
        // The strokes over who waits for the player, as the game blinks them: over their head, or over their house.
        for (std::size_t i = 0; window_ && map_shown_ && i < residents.size() && bubbles < names.bubble.size(); ++i) {
            const auto sign = residents[i].sign;
            const auto* s = walk.Find(residents[i].slot);
            const auto& homes = Homes(snap);
            if (sign == tlc::HeadSign::None || (!s && (i >= homes.size() || !homes[i])))
                continue;
            const auto shown = tlc::signs::At(sign, seen_residents_.Frame());
            const auto key = tlc::signs::KeyOf(sign, shown.drawing);
            const auto at = s ? living::Walk::SignAt(*window_, s->x, s->y - living::FigureCells / tlc::MapSquash)
                              : living::Walk::SignAt(*window_, homes[i]->x, homes[i]->y - homes[i]->height / 2);
            if (!at || !CardHere(key))
                continue;
            const auto& name = names.bubble[bubbles++];
            host.publish_text(u, name[0].c_str(), key.c_str());
            host.publish_i64(u, name[1].c_str(), at->first - living::BubbleSide / 2);
            host.publish_i64(u, name[2].c_str(), at->second - living::BubbleSide / 2);
            host.publish_i64(u, name[3].c_str(), std::int64_t(living::Walk::BubbleScale(window_->zoom)) * shown.scale / 1000);
            PublishAlpha(host, name[4].c_str(), tlc::fx::Mul(tlc::fx::At(tlc::fx::TabIn, late), std::uint8_t(shown.alpha)));
        }
        host.publish_i64(u, "walk.count", std::int64_t(std::min(walk_shown_.size(), tlc::MaxWalkers)));
        host.publish_i64(u, "walk.bubble_count", std::int64_t(bubbles));
        if (window_) {
            host.publish_i64(u, "walk.s", Round(window_->zoom * 1000 * living::CellPx / tlc::MapCellPx));
        }

        // The small card: once the map is there and the picture too. Another resident's, after this one has left.
        const auto index = IndexOf(snap, visit_.Slot());
        if (index != SIZE_MAX) {
            const auto key = snap.residents[index].mii + mii_tag_;
            host.publish_text(u, "map.mii_next", key.c_str());
            if (mii_card_.Drawn() && mii_slot_ != *visit_.Slot()) {
                mii_card_.Leave(now, CardAlpha);
            } else if (visit_.Arrived() && CardHere(key)) {
                if (!mii_card_.Drawn())
                    mii_right_ = visit_.Right();
                mii_card_.Enter(now, CardAlpha);
                mii_slot_ = *visit_.Slot(), mii_shown_ = key;
            }
        } else {
            mii_card_.Leave(now, CardAlpha);
        }
        const bool drawn = mii_card_.Drawn();
        const int aside = mii_right_ ? living::CardSide : 0;
        host.publish_i64(u, "map.has_mii", drawn);
        host.publish_i64(u, "map.mii_live", mii_card_.Live());
        host.publish_i64(u, "map.mii_x", aside);
        host.publish_i64(u, "map.mii_s", mii_card_.Value(now, CardScale));
        PublishAlpha(host, "map.mii_fx", mii_card_.Value(now, CardAlpha));
        PublishCardButton(host, "map.mii_bs", "map.mii_bx", "map.mii_by", Button::Mii, mii_card_.Value(now, CardScale), aside, 1, 106);
        const bool can_go = drawn && index != SIZE_MAX && CanGo(snap, index); // [GO]
        host.publish_i64(u, "map.can_go", can_go);
        host.publish_i64(u, "map.go_live", can_go && mii_card_.Live());
        PublishCardButton(host, "map.go_s", "map.go_x", "map.go_y", Button::Go, mii_card_.Value(now, CardScale), aside, 219, 104);
        if (drawn) {
            host.publish_text(u, "map.mii", mii_shown_.c_str());
            host.publish_text(u, "map.mii_button", (MiiButtonKey + std::to_string(int(snap.lang))).c_str());
        }
        Moving(mii_card_.Moving());
    }
    // [GO] There is a way to them: the game's picture can be read, and nobody has the same name.
    bool CanGo(const Snapshot& snap, std::size_t index) const {
        return textures_.request && CanFind(snap, (*snap.island.residents)[index]);
    }
    static constexpr int BubblesAfter = 10; // frames after the page: the bubbles come in (ours)
    // Every drawing of that bubble is on the host's side: it can turn.
    bool BubbleHere(tlc::thoughts::Kind kind) {
        auto& here = bubble_here_[std::size_t(kind)];
        for (int d = 0; !here; ++d) {
            if (d == tlc::thoughts::Drawings)
                return here = true;
            if (!CardHere(tlc::thoughts::KeyOf(kind, d, tlc::living::BubbleSide)))
                return false;
        }
        return true;
    }
    // The markers on the map on screen, as it was drawn; again only when it changes.
    const std::vector<std::optional<tlc::MarkerSpot>>& Homes(const Snapshot& snap) {
        const auto ground = GroundOnScreen(snap);
        const std::tuple<std::uint32_t, const void*, std::uint32_t> of{snap.generation, ground.get(), walk_.walk.OnNumber()};
        if (!homes_of_ || *homes_of_ != of) {
            homes_ = tlc::MarkerSpots(snap.island, ground.get(), Away(snap.island, walk_.walk.Out(walk_.walk.OnNumber())));
            homes_of_ = of;
        }
        return homes_;
    }

    // [LIGHT] Tick thread: the game's loading icon over the empty map, the first time it is waited for.
    void PublishWait(const EdenDsmodHostApi& host, bool waits) {
        void* u = host.userdata;
        const auto now = Us(tick_at_);
        if (!waits || page_.value_or(tab_) != 0)
            wait_since_.reset();
        else if (!wait_since_)
            wait_since_ = now;
        loading_.Step(now, tlc::loading::Alpha);
        if (wait_since_ && tlc::motion::FramesOf(now - *wait_since_) >= LoadingAfter)
            loading_.Enter(now, tlc::loading::Alpha);
        else if (!wait_since_)
            loading_.Leave(now, tlc::loading::Alpha);
        const bool drawn = loading_.Drawn();
        host.publish_i64(u, "map.wait", drawn);
        if (!drawn)
            return;
        const int picture = tlc::motion::FramesOf(now - Us(started_)) / tlc::loading::Step % tlc::loading::Pictures;
        host.publish_text(u, "map.wait_src", (LoadingKey + std::to_string(picture)).c_str());
        host.publish_i64(u, "map.wait_s", loading_.Value(now, tlc::loading::Scale));
        PublishAlpha(host, "map.wait_fx", loading_.Value(now, tlc::loading::Alpha));
        Moving(loading_.Moving());
    }

    // Tick thread, now and then: what we hold, for the log. Never the locks of the asset worker.
    void LogMemory(const EdenDsmodHostApi& host, const Snapshot& snap, const tlc::GameArt& art) {
        if (memory_next_ > tick_at_)
            return;
        memory_next_ = tick_at_ + MemoryEvery;
        std::size_t faces = 0, models = 0;
        for (const auto& p : snap.portraits)
            faces += p ? p->picture.rgba.size() : 0;
        {
            std::scoped_lock lock{mutex_};
            if (models_)
                models = models_->picture.rgba.size() + models_->id.size() * sizeof(std::uint16_t);
        }
        char line[240];
        std::snprintf(line, sizeof line,
                      "TLC memory: map models %zu KB, map art %zu KB, catalogue %zu KB, art %zu KB, icons %zu KB, portraits %zu KB, walkers %zu KB, %d sent again",
                      models / 1024, map_bytes_ / 1024, catalog_bytes_ / 1024, art.Bytes() / 1024, icon_bytes_ / 1024,
                      faces / 1024, walk_.walk.On() ? walk_.walk.On()->Bytes() / 1024 : std::size_t(0), walk_.walk.Lost());
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
    }

    // E, tick thread: the card of a placed object, once its picture is on the host's side, and the veil
    // with it (Menu_ItemBookInfo_00 In, then Out). Another page or a new save shuts it at once.
    void PublishPlace(const EdenDsmodHostApi& host, const Snapshot& snap) {
        using namespace tlc::motion;
        void* u = host.userdata;
        const auto now = Us(tick_at_);
        if (!Shown(0) || place_of_ != snap.ground_of) {
            place_.reset();
            place_card_ = {};
        }
        place_of_ = snap.ground_of;
        place_card_.Step(now, CardAlpha);
        if (place_) {
            host.publish_text(u, "map.card_next", place_->c_str()); // asked for before it is shown
            if (place_card_.Drawn() && place_shown_ != *place_) {
                place_card_.Leave(now, CardAlpha); // another one: after this one
            } else if (CardHere(*place_)) {
                if (place_card_.Drawn())
                    Return(place_card_, CardAlpha);
                else
                    place_card_.Enter(now, CardAlpha);
                place_shown_ = *place_;
            }
        }
        const bool drawn = place_card_.Drawn();
        if (drawn)
            host.publish_text(u, "map.card", place_shown_.c_str());
        host.publish_i64(u, "map.has_card", drawn);
        host.publish_i64(u, "map.card_live", place_card_.Live());
        host.publish_i64(u, "map.card_s", place_card_.Value(now, CardScale));
        PublishAlpha(host, "map.card_fx", place_card_.Value(now, CardAlpha));
        const auto shop = drawn ? ScreenOfBuilding(PlaceActor(place_shown_)) : std::nullopt; // [SHOP] [STUDIO]
        host.publish_i64(u, "map.can_shop", shop.has_value());
        host.publish_i64(u, "map.shop_live", shop && place_card_.Live());
        PublishCardButton(host, "map.shop_s", "map.shop_dx", "map.shop_dy", Button::ShopOf, place_card_.Value(now, CardScale), 0);
        if (shop)
            host.publish_text(u, "map.shop", (ShelfKey + std::to_string(ShelfOfShop(*shop)) + ":off").c_str());
        PublishAlpha(host, "map.veil", place_card_.Value(now, Veil));
        Moving(place_card_.Moving());
    }

    // From the island's page (or the middle of the relations): the sheet of a resident, on the page
    // of the residents (C2: turned by "nav.tab").
    bool Goto(std::int64_t index) {
        if (!Select(index))
            return false;
        StartTab(ResidentsPage);
        nav_.Keep(); // [SEEN]
        return true;
    }

    // The category of the page of things. Runs serialized with Sample(); stays until changed.
    // C2: on its page, the tiles fade out first (Menu_Item_00 ListSwitchOut); the category changes
    // when they are gone, then they fade in. The bar shows the new one at once.
    bool ChooseShelf(std::int64_t shelf) {
        if (shelf < 0 || std::uint64_t(shelf) >= tlc::ItemsShelfCount)
            return false;
        const auto to = std::size_t(shelf);
        if (items_page_ && !tab_switch_ && to == (shelf_switch_ ? shelf_switch_->to : shelf_))
            outcome_ = tlc::Outcome::Nothing; // [SOUND]
        LeaveItem(); // D2: a thing's card closes with its category
        if (tlc::ByPrice(items_sort_next_) && !ShelfPriced(to))
            items_sort_next_ = tlc::ItemsSort::Save; // [SHOP]
        if (items_page_ && !tab_switch_ && to == std::size_t(tlc::ItemsShelf::Creations))
            return OpenPage(tlc::nav::Workshop); // [STUDIO] the creations have their own page
        if (!items_page_ || tab_switch_) {
            shelf_switch_.reset();
            shelf_press_.reset();
            shelf_ = to;
            return true;
        }
        if (to != (shelf_switch_ && !shelf_switch_->in_at ? shelf_switch_->to : shelf_)) {
            StartSwitch(shelf_switch_, to, tlc::fx::ItemsOut, tlc::fx::ItemsIn);
            shelf_press_ = TabPress{to, StartAt()};
        }
        return true;
    }

    // C2: a tab of the manifest ("tab", its page). Its own page does nothing.
    bool Tab(std::int64_t page) {
        if (page < 0 || std::uint64_t(page) >= tlc::nav::TabCount || (!tab_switch_ && page_ == std::size_t(page)))
            return false;
        StartTab(std::size_t(page));
        return true;
    }

    // [BUILD] [SHOP] [STUDIO] [LOGO] "build_...", "shop_...", "studio_...", "logo_...".
    bool KitAction(std::string_view name, std::int64_t argument) {
        const auto kit = KitOf(name, "", "_");
        if (kit == SIZE_MAX)
            return false;
        KitTick tick{*this, nullptr, kit};
        const bool done = Kit(kit).Act(tick, name, argument);
        if (auto wanted = shop_.TakeWanted(); wanted && done && textures_.request) // [SHOP]
            go_.Seek(std::move(*wanted), Us(Clock::now()));
        return done;
    }
    // Any page, by hand: a button of a page, the icon that returns to the tabs (the last one shown).
    bool OpenPage(int page) {
        if (page < 0 || std::size_t(page) >= Pages.size() || (page == tlc::nav::Build && !build_.Possible()))
            return false;
        if (!tab_switch_ && page_ == std::size_t(page))
            nav_.Tab(Us(StartAt()), page); // there already: the player wants it
        else
            StartTab(std::size_t(page));
        return true;
    }
    bool Home() { return OpenPage(nav_.Home()); }
    // Every action that was done: the button it came from gives way under the finger. The tabs and the
    // categories have their own (PublishTabs, PublishShelves); what opens a card or lights at once has none.
    void Pressed(std::string_view action, std::int64_t argument) {
        const auto button = action == "page_home"     ? Button::Back
                            : action == "open_build"  ? Button::Build
                            : action == "place_shop"  ? Button::ShopOf
                            : action == "locate_item" ? Button::LocateIt
                            : action == "locate_home" ? Button::HomeMap
                            : action == "items_sort"  ? Button::Sort
                            : action == "mii_sheet"   ? Button::Mii // [WALK]
                            : action == "mii_go"      ? Button::Go  // [GO]
                            : action == "tour_next"   ? Button::Tour
                            : action == "pair_meet"   ? Button::Meet
                            : action == "sheet_give" && argument == 1 ? Button::Clothes
                            : action == "item_step"   ? (argument < 0 ? Button::Left : Button::Right)
                                                      : Button::None;
        if (button != Button::None)
            press_ = ButtonPress{button, StartAt()};
    }
    // Every action, once it is known whether it did something.
    void Acted(std::string_view action, std::int64_t argument, bool done) {
        sound_.OnAction(action, !done ? tlc::Outcome::Refused : outcome_.value_or(tlc::Outcome::Done)); // [SOUND]
        seen_residents_.OnAction(action, argument, done); // [SEEN]
    }
    // What the host is told: yes is also what makes it vibrate, for the actions the manifest gives a "haptic"
    // to, and no does nothing at all ("refused": "off"). Two of them do several things under one finger, and only one of
    // these is felt: opening a resident from the map, putting a piece down on the plan.
    bool Felt(std::string_view action, bool done) const {
        return done && (action == "map_tap" ? map_resident_ : true);
    }
    // [GO] Whom an action would send the game to, and what for: the same again leaves the keys under way alone.
    GoBlock::Aim AimOf(std::string_view action, std::int64_t argument) {
        using Aim = GoBlock::Aim;
        const auto snap = Current();
        if (!snap || !snap->island.residents || !go_.Going())
            return {};
        if (action == "map_tap") {
            const auto window = MapWindow();
            const auto who = window && IleAsked() ? ResidentAt(*snap, *window, std::int32_t(std::uint64_t(argument) >> 32), std::int32_t(argument)) : std::nullopt;
            return who ? Aim{Aim::There, *who} : Aim{};
        }
        const bool go = action == "mii_go", give = action == "sheet_give" && (argument == 0 || argument == 1);
        const auto who = go && IleAsked() && mii_card_.Live() ? visit_.Slot() : (go || give) && residents_page_ && !pressed_at_ ? selected_ : std::nullopt;
        return who ? Aim{go ? Aim::There : argument == 0 ? Aim::Food : Aim::Clothes, *who} : Aim{};
    }
    // Every action of the player, before it is done: no page turns under a hand.
    void Touch(std::string_view action, std::int64_t argument) {
        was_going_ = go_.Going(); // [GO] any touch stops the keys, but the building page's own for its own
        const auto kit = KitOf(action, "", "_");
        if (!go_.Toward(AimOf(action, argument)))
            go_.Stopped(kit == 0 ? tlc::pad::Owner::Build : kit == std::size_t(tlc::nav::Draw - tlc::nav::TabCount) ? tlc::pad::Owner::Draw : tlc::pad::Owner::None); // [DESSIN]
        nav_.Touched(Us(StartAt()));
        outcome_.reset(); // [SOUND]
    }
    // From the card of a building: the page of its shop, or of the creations.
    bool OpenShop() {
        const auto shop = place_card_.Live() ? ScreenOfBuilding(PlaceActor(place_shown_)) : std::nullopt;
        if (!shop)
            return false;
        if (*shop == tlc::Screen::Workshop)
            return OpenPage(tlc::nav::Workshop);
        shop_.Choose(*shop);
        wave_shop_ = shop; // [WAVE] the page shows it from the next tick on
        return OpenPage(tlc::nav::Shop);
    }

    // C2: the content's ListSwitch, as the game's menus change their list (src/transitions.h,
    // docs/MOTION_DESIGN.md). It fades out in 4 frames; then the page turns ("nav.tab", page_binds
    // of the manifest without the host's transition) or the category changes; then it fades in, in
    // 6 frames, once the page is there. Background, wave, heading, title and tabs stay.
    struct Switch {
        std::size_t to;                         // page or category
        Clock::time_point out_at;               // start of the fade out (earlier when it starts midway)
        std::optional<Clock::time_point> in_at; // start of the fade in
        bool leaves = false;                    // what is there has begun to fade: it is not held any more (KitReady)
        bool wave = false;                      // [WAVE] behind the wave: nothing fades
        std::optional<Clock::time_point> asked_at{}; // [WAVE] "nav.tab" says it since then
    };
    // Ours: 300 ms without the page (page_binds wait while a finger is down), the content comes back.
    static constexpr int TurnWaitFrames = 18;
    // The invisible group "fx.beat" of the manifest moves 120 ms after each change of "ui.beat":
    // the host then republishes at every frame, 60 Hz (mod_redraw.cpp:909-911), instead of 30.
    static constexpr auto BeatMs = std::chrono::milliseconds(120);
    static constexpr int TabPressFrames = tlc::motion::Last(tlc::motion::TabPress);
    static constexpr int ButtonKeysEnd = 12; // Button_Main_00 "Decide": 18 frames, nothing moves after the 12th
    struct TabPress {
        std::size_t to;
        Clock::time_point at;
    };
    // The other buttons: the round ones have the press of the categories (Button_CategoryIcon_00), those
    // with words or a picture that of the tabs (Button_CategoryText_00), the arrows their own (motion.h).
    enum class Button : std::uint8_t { None, Back, Build, ShopOf, LocateIt, HomeMap, Sort, Left, Right, Mii, Go, Tour, Meet, Clothes };
    struct ButtonPress {
        Button button;
        Clock::time_point at;
    };
    // Tick thread: the scale of a button, in thousandths.
    int PressOf(Button button) const {
        using namespace tlc::motion;
        if (!press_ || press_->button != button)
            return 1000;
        const int f = FramesSince(press_->at);
        return button == Button::Left || button == Button::Right     ? At(ArrowPress, f)
               : button == Button::Sort || button == Button::HomeMap || button == Button::Mii ? At(tlc::motion::TabPress, f)
                                                                      : At(ShelfPress, f);
    }
    void PublishPresses(const EdenDsmodHostApi& host) {
        if (press_ && FramesSince(press_->at) > TabPressFrames) // the longest of them
            press_.reset();
        Moving(press_.has_value());
        void* u = host.userdata;
        host.publish_i64(u, "back.s", PressOf(Button::Back));
        host.publish_i64(u, "map.build_s", PressOf(Button::Build));
        host.publish_i64(u, "sel.map_s", PressOf(Button::HomeMap));
        host.publish_i64(u, "sel.go_s", PressOf(Button::Go)); // [GO]
        host.publish_i64(u, "sel.clothes_s", PressOf(Button::Clothes));
        host.publish_i64(u, "map.tour_s", PressOf(Button::Tour));
        host.publish_i64(u, "rel.meet_s", PressOf(Button::Meet));
        host.publish_i64(u, "inv.sort_s", PressOf(Button::Sort));
        host.publish_i64(u, "inv.left_s", PressOf(Button::Left));
        host.publish_i64(u, "inv.right_s", PressOf(Button::Right));
    }
    // A round button of a card, at (CardButtonX, CardButtonY) from the card's middle: it grows with the card
    // and gives way around its own middle, which moves by "<name>_dx" and "<name>_dy".
    static constexpr int CardButtonX = 452, CardButtonY = 194;
    void PublishCardButton(const EdenDsmodHostApi& host, const char* s, const char* dx, const char* dy, Button button,
                           int card, int x, int from_x = CardButtonX, int from_y = CardButtonY) {
        const int press = PressOf(button);
        const auto back = [&](int from) { return tlc::motion::Round(from * (card / 1000.) * (1000 - press) / 1000.); };
        host.publish_i64(host.userdata, s, tlc::motion::Round(card * press / 1000.));
        host.publish_i64(host.userdata, dx, x + back(from_x));
        host.publish_i64(host.userdata, dy, back(from_y));
    }

    // What moves starts on a tick, never between two: each tick then shows its own frame of the curve.
    // An action comes after the tick on screen (and may come long after it, when the page was hidden).
    Clock::time_point StartAt() const {
        return std::max(tick_at_, Clock::now() - std::chrono::microseconds(tlc::motion::FrameStart(1)));
    }
    Clock::time_point FramesAgo(int frames) const {
        return StartAt() - std::chrono::microseconds(tlc::motion::FrameStart(frames));
    }
    // The same for tlc::motion::Card, in microseconds: Us(StartAt()) to enter or leave from an action,
    // Us(tick_at_) while publishing.
    std::int64_t Us(Clock::time_point t) const {
        return std::chrono::duration_cast<std::chrono::microseconds>(t - started_).count();
    }
    // Something moves at this tick: 60 Hz, and the wave stands still (PublishBeat). Said by whoever
    // publishes it, at every tick of the motion.
    void Moving(bool moving = true) {
        moving_ |= moving;
    }
    std::uint8_t SwitchAlpha(const Switch& s, std::span<const std::uint8_t> out,
                             std::span<const std::uint8_t> in) const {
        return s.in_at ? tlc::fx::At(in, FramesSince(*s.in_at)) : tlc::fx::At(out, FramesSince(s.out_at));
    }
    // A switch, or another destination for the one under way: still fading out, only the destination
    // changes; fading in, it fades out again from where it is, never brighter.
    void StartSwitch(std::optional<Switch>& s, std::size_t to, std::span<const std::uint8_t> out,
                     std::span<const std::uint8_t> in) {
        if (s && s->wave) { // the curtains are closing: another page behind them
            s->to = to, s->asked_at.reset();
            return;
        }
        if (s && !s->in_at) {
            s->leaves |= SwitchAlpha(*s, out, in) < 255;
            s->to = to;
            return;
        }
        const auto alpha = s ? SwitchAlpha(*s, out, in) : std::uint8_t(255);
        int frame = 0;
        while (frame < tlc::fx::Frames(out) && out[std::size_t(frame)] > alpha)
            ++frame;
        s = Switch{to, FramesAgo(frame), std::nullopt, frame > 0};
        beat_at_.reset(); // 60 Hz from the next frame
    }
    void FinishShelf() {
        if (shelf_switch_)
            shelf_ = shelf_switch_->to;
        shelf_switch_.reset();
    }
    void StartTab(std::size_t page) {
        nav_.Tab(Us(StartAt()), int(page));
        FinishShelf();
        if (WaveReady() && !tab_switch_) // [WAVE]
            tab_switch_ = Switch{page, StartAt(), std::nullopt, true, true};
        else
            StartSwitch(tab_switch_, page, tlc::fx::TabOut, tlc::fx::TabIn);
        wave_refused_ = false;
        if (page == tab_ && !(tab_press_ && tab_press_->to == page))
            tab_press_.reset(); // back to the page that was leaving
        else if (!tab_press_ || tab_press_->to != page)
            tab_press_ = TabPress{page, StartAt()};
    }

    // The pictures a page with its own files opens with are asked for from the page before ("kit.a<i>"), as soon as
    // the player or the game goes towards it: else its ground stays bare while they are drawn. Waits: ours.
    static constexpr std::int64_t HandWait = 350'000, GameWait = 1'000'000;
    static constexpr std::size_t KitAheadMost = 40; // as many as the manifest has places
    static bool KitPage(std::size_t page) { return page >= tlc::nav::TabCount && page < std::size_t(tlc::nav::Logo); }
    // The page has them, has been asked for long enough, or cannot be drawn yet anyway.
    bool KitReady(std::size_t page, std::int64_t wait) {
        const KitTick tick{*this, nullptr, page - tlc::nav::TabCount};
        if (!tick.art || page_ == page)
            return true;
        if (kit_next_ != page)
            return false; // asked for from this tick on (KitsAhead)
        const auto since = Us(tick_at_) - Us(kit_next_since_);
        // Two ticks at least: what it says it opens with is what it published at the last one.
        return since >= wait || (FramesSince(kit_next_since_) >= 2 && Kit(page - tlc::nav::TabCount).Loaded(tick));
    }
    // Tick thread, before the kits publish: the one the companion is going to, if any.
    void KitsAhead() {
        std::optional<std::size_t> next;
        if (tab_switch_ && !tab_switch_->in_at)
            next = tab_switch_->to;
        else if (claim_ && claim_->kind && !(nav_.Context() == claim_->kind && nav_.Dismissed()))
            next = std::size_t(claim_->page);
        if (next && (!KitPage(*next) || page_ == *next || (*next == std::size_t(tlc::nav::Build) && !build_.Possible())))
            next.reset();
        if (next && kit_next_ != next)
            kit_next_since_ = tick_at_;
        kit_next_ = next;
    }
    // A page with its own files that has just been turned to comes in with its pictures, not before them: the
    // host draws what it has, and the rest would appear piece by piece.
    void AwaitKit() {
        if (!page_ || *page_ < tlc::nav::TabCount || *page_ == std::size_t(tlc::nav::Logo)) {
            kit_since_.reset(), kit_in_ = false;
            return;
        }
        const KitTick tick{*this, nullptr, *page_ - tlc::nav::TabCount};
        const bool late = tick.art && !std::exchange(kit_art_, tick.art); // in before the game's art: nothing was drawn yet
        if (kit_in_ && kit_page_ == *page_ && !late)
            return;
        if (!kit_since_ || kit_page_ != *page_ || late)
            kit_since_ = tick_at_, kit_page_ = *page_, kit_in_ = false;
        // Two ticks at least: what it opens with is what it published on screen.
        const auto& kit = Kit(*page_ - tlc::nav::TabCount);
        if (!tick.art || (FramesSince(*kit_since_) >= 2 && kit.Loaded(tick)) || Us(tick_at_) - Us(*kit_since_) >= kit.OpenWait()) {
            kit_in_ = true;
            return;
        }
        if (tab_switch_ && tab_switch_->in_at)
            tab_switch_->in_at = tick_at_;
        if (ready_at_ && (!wave_.Active() || wave_.Opening())) // [WAVE] hidden by it: no second fade
            ready_at_ = tick_at_;
    }
    // C2, tick thread, before the pages are published: where the switches are, "nav.tab", the tabs
    // ("tab<k>.src", "tab<k>.s"), the content's opacity ("ui.fx", "inv.fx" for the tiles of things).
    // Only reads the tables: nothing is computed or drawn here.
    void PublishSwitch(const EdenDsmodHostApi& host) {
        using namespace tlc::fx;
        void* u = host.userdata;
        if (tab_ == tlc::nav::Logo && logo_done_ && !tab_switch_) // its own number was published first
            StartAfterLogo();
        // The button says "Carte": the island's page, once its keys have ended (frame 12 of "Decide";
        // cutting the still end is ours). The sheet goes with the page, under the content's fade.
        if (pressed_at_ && !tab_switch_ && FramesSince(*pressed_at_) >= ButtonKeysEnd)
            StartTab(0);
        if (tab_switch_ && tab_switch_->wave)
            TurnBehindWave();
        // To a page with its own files: the one on screen stays a moment, until the other has what it opens with.
        if (tab_switch_ && !tab_switch_->in_at && !tab_switch_->leaves && KitPage(tab_switch_->to)) {
            tab_switch_->leaves = KitReady(tab_switch_->to, HandWait);
            if (!tab_switch_->leaves)
                tab_switch_->out_at = tick_at_;
        }
        if (tab_switch_ && !tab_switch_->wave && !tab_switch_->in_at && FramesSince(tab_switch_->out_at) >= Frames(TabOut)) {
            TakePage(tab_switch_->to); // the content is gone: the page turns
            if (!page_ || *page_ == tab_) { // there (or a host that does not say): it fades in
                tab_switch_->in_at = tick_at_;
                beat_at_.reset(); // a new page: its group starts at rest
            } else if (FramesSince(tab_switch_->out_at) >= TurnWaitFrames) {
                tab_switch_.reset();
            }
        }
        if (tab_switch_ && tab_switch_->in_at && FramesSince(*tab_switch_->in_at) >= Frames(TabIn))
            tab_switch_.reset();
        if (shelf_switch_ && !items_page_)
            FinishShelf();
        if (shelf_switch_ && !shelf_switch_->in_at && FramesSince(shelf_switch_->out_at) >= Frames(ItemsOut)) {
            shelf_ = shelf_switch_->to; // the list is empty: the category changes
            shelf_switch_->in_at = tick_at_;
        }
        if (shelf_switch_ && shelf_switch_->in_at && FramesSince(*shelf_switch_->in_at) >= Frames(ItemsIn))
            shelf_switch_.reset();
        const auto turn = FollowGame(host);
        AwaitKit();
        FollowWave(host); // [WAVE]
        KitsAhead();
        content_ = tab_switch_ && !tab_switch_->wave ? SwitchAlpha(*tab_switch_, TabOut, TabIn) : std::uint8_t(255);
        if (ready_at_ && FramesSince(*ready_at_) < tlc::motion::Last(tlc::motion::MenuIn)) { // the first time
            content_ = Mul(content_, std::uint8_t(tlc::motion::At(tlc::motion::MenuIn, FramesSince(*ready_at_))));
            Moving();
        }
        const auto tiles = shelf_switch_ ? SwitchAlpha(*shelf_switch_, ItemsOut, ItemsIn) : content_;
        Moving(tab_switch_ || shelf_switch_ || pressed_at_);
        host.publish_i64(u, "nav.tab", turn);
        host.publish_i64(u, "ui.fx", content_);
        host.publish_i64(u, "inv.fx", Shown(ItemsPage) ? tiles : 0);
        // A page the host turns to is drawn at once with what was published just before: nothing. Its
        // content comes in from the next tick.
        static const auto names = [] {
            std::array<std::string, Pages.size()> out;
            for (std::size_t i = 0; i < out.size(); ++i)
                out[i] = std::string("fx.") + Pages[i];
            return out;
        }();
        for (std::size_t i = 0; i < names.size(); ++i)
            host.publish_i64(u, names[i].c_str(), Shown(i) ? content_ : 0);
        PublishTabs(host);
        PublishPresses(host);
    }
    // "nav.tab" from now on: nothing of the page before is left to see.
    void TakePage(std::size_t page) {
        tab_ = page;
        if (pressed_at_ && tab_ != ResidentsPage)
            ClearSheet();
        pressed_at_.reset();
    }

    // [WAVE] (page_wave.h) Every change of page goes behind the wave: the curtains close, "nav.tab" turns the
    // page, the new one gets its pictures, the curtains open. Before its own pictures have come once, and from the logo,
    // the old fades. The layout's frames for one of the screen: a tab goes twice as fast (ours).
    static constexpr int WavePace = 1, WaveTabPace = 2;
    // Ours: a page without its own files is uncovered at the latest after so long; before that it needs what it opens
    // with (PageHas), and nothing has been drawn for three ticks.
    static constexpr int WaveWaitFrames = 24, WaveTicks = 3, WaveQuietTicks = 3;
    static constexpr int WaveKitFrames = 90; // ours: one with its own files; its ground is then seen until they are there (AwaitKit)

    // The host has all its pictures. They never change, and every page keeps them in use.
    bool WaveReady() {
        if (wave_ready_ || !tab_ready_for_wave_)
            return wave_ready_;
        std::scoped_lock lock{mutex_};
        if (!wave_places_ || !delivered_.contains(std::string{SwellKey} + "plain"))
            return false;
        for (std::size_t i = 0; i < wave_places_->edges; ++i)
            if (!delivered_.contains(SwellKey + std::to_string(i)))
                return false;
        return wave_ready_ = true;
    }
    // What a page with a tab would else bring in by itself after a moment: its map, its sheet, its web.
    bool PageHas(std::size_t page) const {
        const auto snap = Current();
        if (!snap || !snap->island.residents || snap->island.residents->empty())
            return true;
        return page == 0               ? HomeLoaded()
               : page == ResidentsPage ? selected_ && !wanted_ && !sheet_switch_ && !sheet_veiled_
               : page == RelationsPage ? !web_ || web_ready_
                                       : true;
    }
    // Tick thread: where a switch by hand is.
    void TurnBehindWave() {
        auto& s = *tab_switch_;
        const bool here = !page_ || *page_ == s.to;
        if (!s.asked_at) {
            if (here && tab_ == s.to) { // the page that was leaving after all
                TakePage(s.to); // a sheet that closes goes all the same
                tab_switch_.reset();
                return;
            }
            if (!wave_covered_ || (s.to == std::size_t(tlc::nav::News) && !wave_.Flat()))
                return;
            TakePage(s.to);
            s.asked_at = tick_at_;
            if (page_)
                return;
        }
        // There, or a finger holds it: the page that is there is shown again, and the other comes when it lifts.
        if (here || FramesSince(*s.asked_at) >= TurnWaitFrames)
            tab_switch_.reset();
    }
    // The colour of the place: of the one entered, else of the one left; of the menus between them.
    tlc::wave::Style WaveStyle(std::size_t to) const {
        using tlc::wave::Style;
        const auto from = page_.value_or(tab_);
        const auto page = to >= tlc::nav::TabCount ? to : from;
        if (page != std::size_t(tlc::nav::Shop))
            return page == std::size_t(tlc::nav::Build)      ? Style::Building
                   : page == std::size_t(tlc::nav::Workshop) || page == std::size_t(tlc::nav::Draw) ||
                         page == std::size_t(tlc::nav::Mii) ? Style::Workshop // [DESSIN] [MII]
                   : to == std::size_t(tlc::nav::News)       ? Style::News
                                                              : Style::Menu;
        const auto screen = tlc::nav::ScreenOfContext(nav_.Context());
        const auto store = page != to                       ? shop_.Showing()
                           : tab_switch_ && wave_shop_      ? tlc::shop::StoreOf(*wave_shop_)
                           : tlc::IsShop(screen)            ? tlc::shop::StoreOf(screen)
                                                            : shop_.Showing();
        static constexpr std::array<Style, tlc::shop::StoreCount> Of{Style::Food,     Style::Clothes,  Style::Interior,
                                                                     Style::Goods,    Style::Building, Style::Treasure};
        return store ? Of[std::size_t(*store)] : Style::Menu;
    }
    // Tick thread, after everyone has said which page they want.
    void FollowWave(const EdenDsmodHostApi& host) {
        using namespace tlc::wave;
        const auto now = Us(tick_at_);
        wave_.Step(now);
        tab_ready_for_wave_ = ready_at_ && page_ != std::size_t(tlc::nav::Logo) && tab_ != std::size_t(tlc::nav::Logo);
        if (page_ != wave_page_)
            wave_page_ = page_, wave_turned_ = 0;
        else if (wave_turned_ < 1000)
            ++wave_turned_;
        wave_quiet_ = images_busy_.exchange(false) || images_now_ > 0 ? 0 : std::min(wave_quiet_ + 1, 1000);

        std::optional<std::size_t> to;
        if (tab_switch_ && tab_switch_->wave)
            to = tab_switch_->to;
        else if (!tab_switch_ && nav_.Wanted() && WaveReady() && !wave_refused_)
            to = std::size_t(*nav_.Wanted());
        if (to) {
            const bool tabs = *to < tlc::nav::TabCount && page_.value_or(tab_) < tlc::nav::TabCount;
            if (!wave_.Active()) {
                wave_style_ = WaveStyle(*to);
                wave_full_ = !tabs;
                wave_print_ = CardHere(PrintOf(wave_style_)) ? PrintFrames : 0;
                wave_open_at_.reset();
                door_wave_ = false;
            }
            door_wave_ = !tab_switch_ && (door_wave_ || door_.Shut()); // [DOOR]
            wave_.Close(now, tabs && tab_switch_ ? WaveTabPace : WavePace);
            if (wave_.Covers() && !tabs)
                wave_full_ = true; // another page than at first: it has no bar of tabs to stay under
        } else if (wave_.Active() && !wave_.Opening()) {
            if (!wave_.Covers()) {
                wave_.Open();
            } else if (page_ == std::size_t(tlc::nav::News) && wave_style_ == Style::News) {
                wave_.Cut(); // its own way in begins on the same plain ground
            } else if (door_wave_ && door_.Shut()) {
                wave_open_at_.reset(); // [DOOR] the game's curtain is shut; Doorway::Most at the longest
            } else {
                if (!wave_open_at_)
                    wave_open_at_ = tick_at_;
                const bool kit = page_ && KitPage(*page_);
                const bool drawn = wave_turned_ >= WaveTicks && wave_quiet_ >= WaveQuietTicks && PageHas(page_.value_or(tab_));
                const int waited = FramesSince(*wave_open_at_);
                if ((kit ? kit_in_ || waited >= WaveKitFrames : true) && (drawn || waited >= WaveWaitFrames))
                    wave_.Open();
            }
        }
        if (to)
            wave_open_at_.reset();
        if (!tab_switch_)
            wave_shop_.reset();
        door_wave_ &= wave_.Active();
        PublishCurtains(host);
        wave_covered_ = wave_.Covers(); // what the host has been given: the page may turn from the next tick on
        Moving(wave_.Active());
    }
    void PublishCurtains(const EdenDsmodHostApi& host) {
        using namespace tlc::wave;
        void* u = host.userdata;
        std::shared_ptr<const Places> places;
        {
            std::scoped_lock lock{mutex_};
            places = wave_places_;
        }
        // Its pictures, after those of the first page.
        wave_ahead_ |= tab_ready_for_wave_ && HomeLoaded();
        host.publish_i64(u, "wave.ahead", wave_ahead_ ? std::int64_t(places ? places->edges : 1) : 0);
        const auto print = PrintOf(wave_.Active() ? wave_style_ : Style::Menu);
        host.publish_text(u, "wave.print", wave_ahead_ ? print.c_str() : "");
        const int step = wave_.At();
        const bool on = step > 0 && places;
        host.publish_i64(u, "wave.a", on && !wave_full_);
        host.publish_i64(u, "wave.b", on && wave_full_);
        host.publish_i64(u, "wave.shut_a", on && !wave_full_ && wave_.Covers());
        host.publish_i64(u, "wave.shut_b", on && wave_full_ && wave_.Covers());
        const auto p = on ? places->at[std::size_t(step)] : Place{};
        const auto text = [&](Side s) { return p.size < 0 ? std::string{} : SwellKey + std::to_string(p.picture[s]); };
        char name[24];
        for (std::size_t k = 0; k < Tall.size(); ++k)
            for (const bool full : {false, true}) {
                std::snprintf(name, sizeof name, "wave.%c%zu", full ? 'b' : 'a', k);
                host.publish_i64(u, name, on && p.size == int(k) && wave_full_ == full);
            }
        if (!on)
            return;
        host.publish_text(u, "wave.low", text(Bottom).c_str());
        host.publish_text(u, "wave.high", text(Top).c_str());
        const int tall = p.size < 0 ? 0 : Tall[std::size_t(p.size)];
        const auto y = [&](const char* layer, const std::array<int, 2>& of) {
            // The curtain under its edge, then over it: never past the far side of the screen, it would leave its own uncovered.
            std::snprintf(name, sizeof name, "wave.%s_low", layer);
            host.publish_i64(u, name, of[Bottom]);
            std::snprintf(name, sizeof name, "wave.%s_under", layer);
            host.publish_i64(u, name, std::max(0, of[Bottom] + tall));
            std::snprintf(name, sizeof name, "wave.%s_high", layer);
            host.publish_i64(u, name, of[Top]);
            std::snprintf(name, sizeof name, "wave.%s_over", layer);
            host.publish_i64(u, name, std::min(Height, of[Top]));
        };
        y("back", p.back);
        y("front", p.front);
        const int alpha = AlphaOf(step);
        host.publish_i64(u, "wave.tint", TintOf(wave_style_, alpha));
        host.publish_i64(u, "wave.black", BlackOf(step));
        wave_print_ = CardHere(print) ? std::min(wave_print_ + 1, PrintFrames) : 0;
        host.publish_i64(u, "wave.print_tint", TintOf(wave_style_, alpha * wave_print_ / PrintFrames));
    }
    static constexpr int PrintFrames = 4; // ours: a print that comes late comes softly
    static std::string PrintOf(tlc::wave::Style style) {
        return std::string{SwellKey} + "print" + std::to_string(tlc::wave::Looks[std::size_t(style)].picture);
    }

    // The page is on screen, or the host does not say which one is.
    bool Shown(std::size_t page) const { return !page_ || *page_ == page; }

    // The first page has been seen: the island.
    void StartAfterLogo() {
        tab_ = 0;
        nav_.Start(int(tab_));
    }

    // Tick thread: what the game does, and the page it asks for. Returns "nav.tab". A turn is asked for
    // during one tick (context_nav.h); once the page is there its content comes in, like a menu of the
    // game. The old one does not fade out first: the game did not wait for it either (ours).
    std::int64_t FollowGame(const EdenDsmodHostApi& host) {
        if (tab_ == tlc::nav::Logo)
            return std::int64_t(tab_);
        bool finger = false;
        for (const auto* view : HeldViews)
            finger |= host.get_i64 && host.get_i64(host.userdata, view, 0) != 0;
        if (tab_switch_) { // by hand: that one first
            nav_.Touched(Us(tick_at_));
        }
        const int was = nav_.Context();
        if (door_.Late(Us(tick_at_))) { // [DOOR] neither the shop nor the island came
            claim_ = tlc::nav::Doorway::Out(look_count_);
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, "TLC door: nothing came");
        }
        auto claim = claim_;
        if (claim && claim->kind && claim->page == tlc::nav::Build && !build_.Possible())
            claim = tlc::nav::Claim{.sample = claim->sample}; // the game builds, but that page would be empty
        if (const auto visit = seen_residents_.Claim(nav_.Context())) // [SEEN] a name read is proof, whatever the signs say
            claim = visit;
        // A context that begins turns no page before that page has what it opens with (NoPage: it is followed all the same).
        // [DOOR] On the way into a shop it waits behind the curtain, shut already.
        if (!(door_.Entering() && WaveReady() && !wave_refused_) && claim && claim->kind && KitPage(std::size_t(claim->page)) && page_ && *page_ != std::size_t(claim->page) &&
            (nav_.Context() == 0 || nav_.Context() == claim->kind) && !KitReady(std::size_t(claim->page), GameWait))
            claim->page = tlc::nav::NoPage;
        // [WAVE] The page turns behind the wave. One that a finger held is asked for again without it: it would close
        // over and over.
        const bool asking = nav_.Asking(), flat = wave_style_ != tlc::wave::Style::News || wave_.Flat();
        const int page = nav_.Step(Us(tick_at_), claim, page_ ? std::optional{int(*page_)} : std::nullopt, false, finger,
                                   !WaveReady() || wave_refused_ || (wave_covered_ && flat));
        wave_refused_ = !nav_.Turned() && nav_.Context() == was && (wave_refused_ || asking);
        if (nav_.Context() != was) {
            context_.since = Us(tick_at_);
            unsure_ = false;
        }
        context_.screen = tlc::nav::ScreenOfContext(unsure_ || (door_.Entering() && !door_wave_) ? 0 : nav_.Context()); // [DOOR] not in the shop yet
        if (nav_.Turned()) {
            tab_ = std::size_t(nav_.Page());
            tab_press_.reset();
            if (ready_at_ && !wave_.Active())
                ready_at_ = tick_at_;
        }
        FollowVisit(); // [SEEN]
        return nav_.Asking() ? std::int64_t(page) : std::int64_t(tab_);
    }
    // [SEEN] The sheet of the resident the game shows, on the page it has turned to; at the end of the visit, the
    // sheet that was there before. A sheet the player opens meanwhile is theirs, and stays (ContextNav::Keep).
    void FollowVisit() {
        const auto snap = Current();
        const auto subject = nav_.Subject(tlc::nav::Residents);
        if (subject) {
            if (nav_.Held() || followed_ == subject || !snap || IndexOf(*snap, subject) == SIZE_MAX)
                return;
            if (!followed_)
                before_ = wanted_ ? wanted_ : selected_;
            followed_ = subject;
            // The page has just been turned for them: the sheet of another one, that nobody has seen yet, is not shown.
            sheet_veiled_ = nav_.Turned() && selected_;
            piece_.reset();
            Select(std::int64_t(IndexOf(*snap, subject)));
            return;
        }
        if (!followed_)
            return;
        if (pressed_at_) { // the way to the map is being pressed: the sheet goes with the page
            followed_.reset();
            return;
        }
        // Over, or the player's: what they chose, else what they had.
        const bool shown = (wanted_ ? wanted_ : selected_) == followed_;
        followed_.reset();
        piece_.reset();
        if (const auto index = snap && before_ ? IndexOf(*snap, before_) : SIZE_MAX; shown && index != SIZE_MAX && !nav_.Dismissed())
            Select(std::int64_t(index));
    }
    // [SEEN] A row of the list, under the finger.
    bool OpenSheet(std::int64_t index) {
        if (!Select(index))
            return false;
        nav_.Keep();
        return true;
    }

    // The tab asked for lights at the first tick, on the page that leaves, and the next page goes on
    // with its press (Button_CategoryText_00 Decide), 12 frames.
    void PublishTabs(const EdenDsmodHostApi& host) {
        if (tab_press_ && FramesSince(tab_press_->at) >= TabPressFrames)
            tab_press_.reset();
        Moving(tab_press_.has_value());
        const auto on = tab_switch_ ? tab_switch_->to : tab_;
        char name[16], key[40];
        for (std::size_t k = 0; k < tlc::nav::TabCount; ++k) {
            std::snprintf(name, sizeof name, "tab%zu.src", k);
            std::snprintf(key, sizeof key, "%s%zu:%s%s", TabKey, k, k == on ? "on" : "off", LangTag().c_str());
            host.publish_text(host.userdata, name, key);
            std::snprintf(name, sizeof name, "tab%zu.s", k);
            host.publish_i64(host.userdata, name,
                             tab_press_ && tab_press_->to == k
                                 ? tlc::motion::At(tlc::motion::TabPress, FramesSince(tab_press_->at))
                                 : 1000);
        }
    }

    // Tick thread, after everything else: "ui.beat" while anything moves (Moving), then the wave. It
    // stands still meanwhile, then goes on where it was.
    void PublishBeat(const EdenDsmodHostApi& host) {
        if (moving_ && (!beat_at_ || tick_at_ - *beat_at_ >= BeatMs)) {
            beat_ = !beat_;
            beat_at_ = tick_at_;
        }
        if (!moving_)
            beat_at_.reset();
        if (moving_ && !wave_stopped_at_)
            wave_stopped_at_ = tick_at_;
        if (!moving_ && wave_stopped_at_) {
            wave_stopped_ += tick_at_ - *wave_stopped_at_;
            wave_stopped_at_.reset();
        }
        host.publish_i64(host.userdata, "ui.beat", beat_);
        if (wave_art_)
            PublishWave(host, *wave_art_);
    }

    // An opacity of its own, under the content's: 0 to 255, the index of the 256 tints that
    // tools/build.py gives the images bound to it (FX_OWN).
    void PublishAlpha(const EdenDsmodHostApi& host, const char* name, int alpha) const {
        const auto page = std::ranges::find_if(PagePrefixes, [&](auto prefix) { return std::string_view{name}.starts_with(prefix); });
        const bool here = page == PagePrefixes.end() || Shown(std::size_t(page - PagePrefixes.begin()));
        host.publish_i64(host.userdata, name, here ? tlc::fx::Mul(content_, std::uint8_t(std::clamp(alpha, 0, 255))) : 0);
    }

    // Runs serialized with Sample(). The selection is a save slot, so it survives a new save.
    bool Select(std::int64_t index) {
        const auto snap = Current();
        if (!snap || !snap->island.residents || index < 0 ||
            std::uint64_t(index) >= snap->island.residents->size()) {
            return false;
        }
        const auto slot = (*snap->island.residents)[std::size_t(index)].slot;
        if (residents_page_ && (wanted_ ? wanted_ : selected_) == slot && !pressed_at_)
            outcome_ = tlc::Outcome::Nothing; // [SOUND] the sheet already there
        pressed_at_.reset();
        wanted_.reset();
        if (selected_ != slot) {
            wanted_ = slot;
            std::scoped_lock lock{mutex_};
            epoch_ = sent_bytes_ / EpochBytes;
        }
        return true;
    }
    // The foods take the place of the relations on the sheet, or give it back (the game's FoodListIn
    // and FoodListOut). The choice stays from one resident to the next, until the sheet closes.
    bool SwitchTastes() {
        if (!selected_)
            return false;
        const int f = tastes_at_ ? tlc::motion::FoodTurn(!tastes_, FramesSince(*tastes_at_)) : 0;
        tastes_ = !tastes_;
        tastes_at_ = FramesAgo(f); // turned back midway: from where they are
        return true;
    }
    // The page of relations: who is in the middle (an index in the list), as the list's rows choose.
    bool Focus(std::int64_t index) {
        const auto snap = Current();
        if (!snap || !snap->island.residents || index < 0 || std::uint64_t(index) >= snap->island.residents->size())
            return false;
        const auto slot = (*snap->island.residents)[std::size_t(index)].slot;
        if (focus_ == slot)
            outcome_ = tlc::Outcome::Nothing; // [SOUND]
        Recenter(slot);
        return true;
    }
    // A tap on the picture of relations, at (x, y) in it ("$tap"): a resident around opens the card
    // of their tie, the same one again puts them in the middle; the field closes the card, and so does
    // the middle, which opens its sheet when there is none.
    bool RelationTap(std::int64_t packed) {
        const auto snap = Current();
        if (!snap || !relations_page_ || !web_ || !focus_)
            return false;
        // The web is changing: the last tap waits for the new one (PublishRelations).
        if (web_->slot != *focus_ || (recentre_ && !web_ready_)) {
            late_tap_ = packed;
            outcome_ = tlc::Outcome::Nothing; // [SOUND]
            return true;
        }
        if (!web_ready_ || web_revision_ != snap->revision)
            return false;
        const auto x = float(std::int32_t(std::uint64_t(packed) >> 32)), y = float(std::int32_t(packed));
        const auto at = tlc::RelationAt(web_->layout, x, y - float(RiseAt(tick_at_)), tlc::RelationSlop);
        if (at == web_->ties.size() && !pair_)
            return Goto(std::int64_t(IndexOf(*snap, focus_)));
        if (at >= web_->ties.size()) {
            outcome_ = pair_ ? tlc::Outcome::Closed : tlc::Outcome::Nothing; // [SOUND]
            ClosePair();
            return true;
        }
        const auto slot = web_->ties[at];
        if (pair_ == slot) {
            outcome_ = tlc::Outcome::Moved; // [SOUND]
            Recenter(slot);
            return true;
        }
        pair_ = slot;
        if (const auto middle = IndexOf(*snap, web_->slot); at < snap->residents[middle].pairs.size())
            Renew(pair_tag_, snap->residents[middle].pairs[at]);
        pair_at_ = StartAt();
        if (card_slot_ != slot)
            card_.Leave(Us(StartAt()), tlc::motion::PairAlpha);
        return true;
    }
    // A tap on the card of a pair: the other resident takes the middle.
    bool PairTap(std::int64_t) {
        if (!pair_ || !card_.Live() || card_slot_ != *pair_)
            return false;
        Recenter(*pair_);
        return true;
    }

    // The sheet closes at the end of the button's animation, as the game's screens do.
    bool Close() {
        wanted_.reset();
        if (pressed_at_)
            outcome_ = tlc::Outcome::Nothing; // [SOUND]
        if (selected_ && !pressed_at_)
            pressed_at_ = StartAt();
        return true;
    }

    // B2: a tap on the outfit, at (x, y) in its zone ("$tap"): the name of the piece there, in a
    // balloon over the card; another piece shows its own, the same one again or the card around
    // closes it. Only what is published changes: nothing reaches the game nor the save.
    bool PieceTap(std::int64_t packed) {
        const bool large = shown_.visit != 0; // [SEEN]
        const auto snap = Current();
        const auto index = snap ? IndexOf(*snap, selected_) : SIZE_MAX;
        if (!snap || index >= snap->residents.size() || pressed_at_)
            return false;
        const auto& r = (*snap->island.residents)[index];
        const auto x = int(std::int32_t(std::uint64_t(packed) >> 32)), y = int(std::int32_t(packed));
        const auto at = tlc::OutfitPieceAt(r.outfit ? r.outfit->size() : 0, tlc::PieceZoneLeft + x, tlc::PieceZoneTop + y, large);
        if (at == SIZE_MAX || piece_ == at)
            outcome_ = piece_ ? tlc::Outcome::Closed : tlc::Outcome::Nothing, piece_.reset(); // [SOUND]
        else
            piece_ = at;
        return true;
    }

    bool LoadImage(const EdenDsmodHostApi& host, const char* key, void* receiver, EdenDsmodImageSink sink) {
        if (!key || !sink)
            return false;
        const std::string asked_key = key;
        const std::string name = asked_key.substr(0, asked_key.find('#')); // see View
        const auto start = Clock::now();
        const Busy busy{images_now_, images_busy_}; // [WAVE]
        std::unique_lock drawing{draw_mutex_}; // [LANG] one language from the first letter to the last
        // [LOGO] The save speaks another language than the art just opened: the save worker is about to put the right one
        // in place, and waits for draw_mutex_. Refusing meanwhile would cost the picture: the host waits 2 s after a
        // refusal, then asks only if something repaints the widget (Eden Duo 1.4.2).
        for (const auto until = start + SpeakWait; !Spoken() && Clock::now() < until;) {
            drawing.unlock();
            {
                std::unique_lock lock{mutex_};
                spoken_.wait_for(lock, std::chrono::milliseconds(20));
            }
            drawing.lock();
        }
        // A key is a digest of what it shows: one of the previous snapshot still shows the right
        // picture. The host's queue is long (one worker, nothing dropped): it often asks for those.
        std::shared_ptr<const Snapshot> snap, owner;
        {
            std::scoped_lock lock{mutex_};
            snap = snapshot_;
            owner = previous_;
            if (!rom_host_)
                rom_host_ = host; // [LANG]
        }
        const Ask* ask = nullptr;
        if (const auto it = snap ? snap->asks.find(name) : decltype(snap->asks.find(name)){}; snap && it != snap->asks.end()) {
            ask = &it->second;
            owner = snap;
        } else if (const auto old = owner ? owner->asks.find(name) : decltype(owner->asks.find(name)){};
                   owner && old != owner->asks.end()) {
            ask = &old->second;
        }
        const bool asked = ask != nullptr;
        std::optional<tlc::Picture> pic;
        if (asked && ask->kind == Ask::Terrain) {
            pic = DrawMap(host, *owner, ask->resident, owner != snap, asked_key.find(ModelsTag) != std::string::npos,
                          WalkNumber(asked_key), ask->bond);
        } else if (const auto art = Art(host); art && (!snap || snap->lang == art->Language())) {
            // [LANG] The pictures with words that a save does not change: "<key>:<language>". One of another language is
            // a key of before the change: nobody waits for it any more.
            const auto colon = name.rfind(':');
            const auto spoken = NumberAfter(std::string_view{name}.substr(colon == name.npos ? name.size() : colon), ":");
            const auto lang = spoken == std::size_t(art->Language()) ? std::optional{art->Language()} : std::nullopt;
            const auto plain = std::string_view{name}.substr(0, colon); // without it
            std::shared_ptr<const tlc::living::Cast> cast;                 // [WALK]
            if (const auto* figure = walk_.walk.PictureOf(name, cast)) {
                pic = *figure;
            } else if (name.starts_with(EdgeKey)) {
                const int index = std::atoi(name.c_str() + std::strlen(EdgeKey));
                if (index >= 0 && index < tlc::WaveEdges)
                    pic = tlc::GameArt::WaveEdge(index);
            } else if (asked) {
                pic = Draw(host, *art, *owner, *ask);
            } else if (name.starts_with(WaveKey)) {
                pic = art->WavePicture();
            } else if (name == FrameKey) {
                pic = art->MapFrame();
            } else if (name.starts_with(ButtonKey)) {
                const bool rest = plain == std::string{ButtonKey} + "-1";
                if (const auto frame = NumberAfter(plain, ButtonKey); lang && (rest || (frame && *frame <= std::size_t(tlc::ButtonFrames))))
                    pic = art->Button(Say(*lang, tlc::Word::MapButton), rest ? std::nullopt : std::optional{int(*frame)});
            } else if (name.starts_with(TabKey)) {
                const bool on = plain.ends_with(":on");
                if (const auto page = NumberAfter(plain.substr(0, plain.size() - (on ? 3 : 4)), TabKey);
                    lang && page && *page < tlc::nav::TabCount && (on || plain.ends_with(":off"))) {
                    std::array<std::string, tlc::nav::TabCount> labels;
                    for (std::size_t i = 0; i < labels.size(); ++i)
                        labels[i] = Say(*lang, tlc::After(tlc::Word::TabIsland, i));
                    const auto icon = tlc::tabs::Draw(*art, [&](const std::string& p) { return ReadGame(host, p); }, HostAstc(),
                                                      tlc::tabs::Chosen[*page], on); // [DEBUT]
                    pic = art->Tab(labels, *page, on, icon ? &*icon : nullptr);
                }
            } else if (name.starts_with(ShelfKey)) {
                const bool on = name.ends_with(":on");
                if (const auto shelf = NumberAfter(name.substr(0, name.size() - (on ? 3 : 4)), ShelfKey);
                    shelf && *shelf < tlc::ItemsShelfCount && (on || name.ends_with(":off")))
                    pic = art->ShelfIcon(*shelf, on);
            } else if (name.starts_with(ItemsKey) && snap) {
                pic = DrawShelf(host, *art, *snap, name);
            } else if (name.starts_with(ItemKey) && snap) {
                pic = DrawItem(host, *art, *snap, name);
            } else if (name.starts_with(CardKey) && snap) { // D2
                pic = DrawCard(host, *art, *snap, name);
            } else if (const auto arrow = NumberAfter(name, ArrowKey)) { // D2
                if (*arrow < 2)
                    pic = art->PageArrow(*arrow == 1);
            } else if (const auto sort = NumberAfter(plain, SortKey)) { // D2
                if (lang && *sort < tlc::ItemsSortCount)
                    pic = art->SortButton(tlc::ItemsSort(*sort), *ItemWords(host, *lang));
            } else if (name.starts_with(PlaceKey) && snap) { // E
                pic = DrawPlace(host, *art, *snap, name);
            }
            // [B] the pictures of the page of relations ("else if", as above)
            else if (name == FieldKey) {
                pic = art->RelationsField();
            }

            // [D] the pictures of the cards and the lists
            else if (name == VeilKey)
                pic = tlc::GameArt::Veil();
            else if (name == CardFrameKey)
                pic = art->CardFrame();

            // [F] the pictures of the integration
            else if (name == LocateKey)
                pic = art->LocateButton();

            // [WAVE] an edge, a print, or what both are stretched from
            else if (name.starts_with(SwellKey))
                pic = DrawSwell(host, std::string_view{name}.substr(std::strlen(SwellKey)));

            // [LIGHT] [WALK] what lives on the map, and the way back to it
            else if (const auto wait = NumberAfter(name, LoadingKey))
                pic = loading_icon_.Draw(*art, [&](const std::string& p) { return ReadGame(host, p); }, *wait);
            else if (name.starts_with(TiesTitleKey)) {
                if (lang)
                    pic = art->TiesTitle();
            } else if (name.starts_with(MiiButtonKey)) {
                if (lang)
                    pic = art->Button(Say(*lang, tlc::Word::SheetButton), std::nullopt);
            } else if (name.starts_with(ReturnKey)) {
                const bool rest = plain == std::string{ReturnKey} + "-1";
                if (const auto frame = NumberAfter(plain, ReturnKey); lang && (rest || (frame && *frame <= std::size_t(tlc::ButtonFrames))))
                    pic = art->Button(Say(*lang, tlc::Word::MapButton), rest ? std::nullopt : std::optional{int(*frame)}, true);
            }

            // 0.8.0: the bar of every page, and the way to the building page
            else if (name.starts_with(tlc::thoughts::MarkKey)) // [SEEN]
                pic = SeenBlock::Draw(*art, name);
            else if (name.starts_with(tlc::signs::SignKey))
                pic = tlc::signs::Draw(*art, [&](const std::string& p) { return ReadGame(host, p); }, name);
            else if (name.starts_with(CornerKey)) // of the map
                pic = tlc::GameArt::MapCorner(std::atoi(name.c_str() + std::strlen(CornerKey)));
            else if (name == BackKey)
                pic = art->BackButton();
            else if (name == GoKey || name == MeetKey || name == ClothesKey) // [GO] the game's own signs, in ink
                pic = InkButton(host, *art, name == ClothesKey ? "MiiTouch_Menu_00" : "Button_Island_00",
                                name == GoKey ? "IconMiiList^w" : name == MeetKey ? "IconMiiListLift^w" : "IconChangingClothes^w");
            else if (const auto left = NumberAfter(name, TourKey)) { // the sign of the key Y, with its number, as the game
                if (const auto base = InkButton(host, *art, "Button_Island_00", "IconMiiList^w")) {
                    tlc::GameArt::Canvas c{*art, int(base->width), int(base->height)};
                    c.Lay(*base, 0, 0);
                    constexpr float R = 19;
                    const float x = float(base->width) - R - 8, y = R + 8;
                    c.Paint(x - R, y - R, 2 * R, 2 * R, [&](float px, float py, tlc::draw::Colour& out) {
                        out = tlc::draw::Raw(255, 242, 0);
                        return std::clamp(R + .5f - std::hypot(px - x, py - y), 0.f, 1.f);
                    });
                    c.Text(x, y, std::to_string(*left), {0.55f, tlc::draw::Raw(0, 34, 64)}, 1);
                    pic = c.Finish();
                }
            }
            else if (name == BuildIconKey) {
                if (const auto icon = tlc::LayoutPictures([&](const std::string& p) { return ReadGame(host, p); },
                                                          "Button_IEBbuild_00", {"IconBuild^w"}, HostAstc(), 80))
                    pic = art->IconButton(icon->front());
            }
            // [BUILD] [SHOP] [STUDIO] [LOGO] the pictures of the pages with their own files
            else if (const auto kit = KitOf(name, KitPrefix, ":"); kit != SIZE_MAX) {
                const KitDraw draw{*this, host, *art, snap.get(), art->Language()};
                pic = Kit(kit).Draw(draw, name.substr(std::strlen(KitPrefix) + KitWords[kit].size() + 1));
            }
        }
        LogImage(host, name, MsSince(start), asked, asked && owner == snap, pic.has_value());
        if (!pic) {
            std::scoped_lock lock{mutex_};
            refused_.Refused(asked_key, Us(Clock::now())); // [LOGO]
            return false;
        }
        sink(receiver, pic->width, pic->height, pic->rgba.data(), pic->rgba.size());
        walk_.walk.Sent(name, Us(Clock::now()) / 1000); // [WALK]
        std::scoped_lock lock{mutex_};
        delivered_[asked_key] = {Clock::now(), sent_bytes_};
        refused_.Came(asked_key); // [LOGO]
        if (asked && ask->kind == Ask::Terrain && ask->resident == SIZE_MAX)
            map_host_ = host; // a map is there: its models can be drawn (AskModels)
        if (!files_host_)
            files_host_ = host; // [SOUND] the game's files are open (AskSounds)
        sent_bytes_ += pic->rgba.size();
        if (sent_bytes_ - forgot_at_ >= EpochBytes) { // now and then, not at every picture
            forgot_at_ = sent_bytes_;
            std::erase_if(delivered_, [&](const auto& d) {
                const auto base = d.first.substr(0, d.first.find('#'));
                return sent_bytes_ - d.second.bytes > ForgetBytes && !FixedKey(base) &&
                       !(snapshot_ && snapshot_->asks.contains(base));
            });
        }
        return true;
    }

    // [LOGO] Nothing drawn now would be in two languages.
    bool Spoken() const {
        std::scoped_lock lock{mutex_};
        return !art_ || !snapshot_ || snapshot_->lang == art_->Language() || stop_;
    }
    static constexpr auto SpeakWait = std::chrono::seconds(3); // ours: at most

    // [WAVE] Asset worker, under draw_mutex_.
    struct Busy {
        std::atomic<int>& now;
        std::atomic<bool>& was;
        Busy(std::atomic<int>& n, std::atomic<bool>& w) : now{n}, was{w} { ++now; }
        ~Busy() { was = true, --now; }
    };
    std::optional<tlc::Picture> DrawSwell(const EdenDsmodHostApi& host, std::string_view what) {
        const auto read = [&](const std::string& p) { return ReadGame(host, p); };
        if (const auto print = NumberAfter(what, "print"))
            return tlc::wave::Art::Print(read, *print);
        if (!wave_masks_.Load(read))
            return std::nullopt;
        {
            std::scoped_lock lock{mutex_};
            wave_places_ = wave_masks_.Where();
        }
        if (what == "plain")
            return tlc::wave::Art::Plain();
        const auto edge = NumberAfter(what, "");
        return edge ? wave_masks_.Edge(*edge) : std::nullopt;
    }

    // Asset worker. The graphs of relations, slow pictures and keys of the previous snapshot: what
    // makes a picture late. The kind and the end of the digest only, never a name.
    static void LogImage(const EdenDsmodHostApi& host, std::string_view name, int ms, bool asked, bool current, bool ok) {
        constexpr std::string_view Prefix = "module:tlc:";
        if (!host.log || !name.starts_with(Prefix))
            return;
        const auto rest = name.substr(Prefix.size());
        const auto kind = rest.substr(0, rest.find(':'));
        if (kind != "graph" && ms <= SlowPictureMs && !(asked && !current))
            return;
        const auto tail = name.substr(name.size() - std::min<std::size_t>(8, name.size()));
        char line[128];
        std::snprintf(line, sizeof line, "TLC image %.*s %.*s drawn %d ms asked=%d current=%d ok=%d",
                      int(std::min<std::size_t>(kind.size(), 16)), kind.data(), int(tail.size()), tail.data(), ms,
                      int(asked), int(current), int(ok));
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
    }

private:
    // Asks the host for a copy of the game's picture, or takes the one that is ready, and says which screen
    // it shows. The worker gets it too when the list of residents seems to be open; busy with the previous
    // one, it misses this one, and nothing waits for it.
    void Look(const EdenDsmodHostApi& host) {
        const auto now = tick_at_;
        const bool resumed = look_tick_ && now - *look_tick_ > LookGap;
        look_tick_ = now;
        if (resumed) { // the second screen was hidden: what was seen is the past, and so is the copy under way
            if (ticket_)
                textures_.cancel(textures_.userdata, ticket_);
            ticket_ = 0;
            claim_.reset();
            door_.Forget(); // [DOOR]
            context_.seen = {};
            seen_since_ = Us(now);
            unsure_ = nav_.Context() != 0;
            seen_residents_.Look(nullptr, {}, nullptr, nullptr); // [SEEN]
        }
        std::int32_t status = 0;
        if (!ticket_) {
            const bool keys = go_.driver.Busy() || build_.Watching() || draw_.Watching() || mii_.Watching(); // [GO] [BUILD] they follow what the game shows, locked or not
            const auto pace = tlc::nav::LookPace::After(nav_.Doubting() || seen_residents_.Doubting() || keys, false, look_list_, look_failures_);
            const bool dark = tab_ == tlc::nav::Logo && logo_.Dark(); // [LOGO] refused at once by the host: it costs little
            // [DOOR] On the island a shop may be entered, in a shop it may be left: as soon as the host lets us.
            const bool sharp = (door_.Shut() || context_.seen.screen == tlc::Screen::Island || tlc::IsShop(context_.seen.screen)) &&
                               !look_list_ && pace <= tlc::nav::LookPace::Normal && !dark;
            if (look_at_ && now - *look_at_ < std::chrono::microseconds(dark ? tlc::nav::LookPace::Dark : sharp ? tlc::nav::LookPace::Sure : pace))
                return;
            look_at_ = now;
            EdenDsmodTextureRequest request{};
            request.struct_size = sizeof request;
            request.format = EDEN_DSMOD_TEXTURE_RGBA8;
            request.width = tlc::FrameWidth;
            request.height = tlc::FrameHeight;
            request.flags = EDEN_DSMOD_TEXTURE_REQUIRE_RENDER_TARGET | EDEN_DSMOD_TEXTURE_REQUIRE_SRGB;
            ticket_ = textures_.request(textures_.userdata, &request, &status);
            if (ticket_)
                return;
        } else {
            EdenDsmodTextureInfo info{};
            info.struct_size = sizeof info;
            status = textures_.poll(textures_.userdata, ticket_, frame_.data(), frame_.size(), &info);
            if (status == EDEN_DSMOD_TEXTURE_PENDING)
                return;
            if (status == EDEN_DSMOD_TEXTURE_INVALID)
                textures_.cancel(textures_.userdata, ticket_);
            ticket_ = 0;
            if (status == EDEN_DSMOD_TEXTURE_READY && info.size != tlc::FrameBytes)
                status = EDEN_DSMOD_TEXTURE_INVALID;
        }
        if (status != look_status_) {
            look_status_ = status;
            char line[64];
            std::snprintf(line, sizeof line, "TLC picture of the game: status %d", int(status));
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
        }
        const bool ready = status == EDEN_DSMOD_TEXTURE_READY;
        game_drawn_ |= ready || status == EDEN_DSMOD_TEXTURE_UNSUPPORTED; // [LOGO] or it cannot be known this way
        look_failures_ = ready ? 0 : look_failures_ + 1;
        See(host, ready ? tlc::ScreenOf({frame_.data(), 1}) : tlc::Seen{}, ready);
        if (ready && context_.seen.screen == tlc::Screen::Island) // [LIVE] any other screen: where it was
            room_ = tlc::InHouse({frame_.data(), 1});
        seen_residents_.Look(ready ? frame_.data() : nullptr, context_.seen, Current(), wave_art_); // [SEEN]
        tlc::pad::Picture picture{context_.seen.screen, look_count_, Us(look_at_.value_or(now))}; // [GO] [BUILD]
        go_.Read(ready ? frame_.data() : nullptr, picture);
        draw_.Look(ready ? frame_.data() : nullptr, picture.sample, picture.asked_at); // [DESSIN]
        draw_.Aim(picture);
        if (ready) // [MII]
            mii_.Look(frame_.data(), picture.sample, picture.asked_at);
        if (ready)
            go_.Look(frame_.data(), picture, Current(), wave_art_);
        build_.Look(ready ? frame_.data() : nullptr, picture.sample, picture.asked_at);
#ifdef TLC_WITNESS
        witness_.See(ready ? frame_.data() : nullptr, context_.seen, int(status), int(page_.value_or(tab_)), Us(now));
#endif
        look_list_ = ready && tlc::MayBeResidentList(frame_.data());
        const auto snap = look_list_ ? Current() : nullptr;
        if (!snap || !snap->island.residents)
            return;
        {
            std::scoped_lock lock{mutex_};
            if (list_ready_)
                return; // the worker is still busy with the previous one
            list_frame_.swap(frame_); // the worker's until it clears the flag
            list_ready_ = true;
        }
        wake_.notify_all();
    }
    // One more reading. A line in the log at each change: the new screen, how long the last one lasted.
    void See(const EdenDsmodHostApi& host, const tlc::Seen& seen, bool ready) {
        ++look_count_;
        claim_ = tlc::nav::ClaimOf(seen.screen, look_count_);
        if (claim_ && claim_->page == tlc::nav::Shop && !shop_.Helps(seen.screen)) // [SHOP] nothing to say: the tab stays
            claim_->page = tlc::nav::NoPage;
        { // [DOOR] on a splash, the shop it leads to
            const auto shop = tlc::nav::Doorway::ShopOf(seen.splash);
            auto there = tlc::nav::ClaimOf(shop, look_count_);
            if (there && (there->page == tlc::nav::Shop ? !shop_.Helps(shop) : there->page == tlc::nav::Build && !build_.Possible()))
                there.reset();
            claim_ = door_.Read(Us(tick_at_), seen, claim_, there);
        }
        unsure_ &= !claim_ || claim_->kind != nav_.Context();
        context_.can_see |= ready;
        context_.seen_at = Us(tick_at_);
        if (seen == context_.seen)
            return;
        char line[96], place[8] = "";
        if (seen.splash != tlc::Splash::None)
            std::snprintf(place, sizeof place, "-%d", int(seen.splash));
        std::snprintf(line, sizeof line, "TLC context %s%s after %lld ms", tlc::ScreenName(seen.screen), place,
                      static_cast<long long>((Us(tick_at_) - seen_since_) / 1000));
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
        context_.seen = seen;
        seen_since_ = Us(tick_at_);
    }

    // --- 0.8.0: the pages with their own files (page_kit.h) ---
    static constexpr const char* KitPrefix = "module:tlc:";
    // Which of them `text` is for: `before`, its word, `after`; SIZE_MAX: none.
    static std::size_t KitOf(std::string_view text, std::string_view before, std::string_view after) {
        if (!text.starts_with(before))
            return SIZE_MAX;
        text.remove_prefix(before.size());
        for (std::size_t i = 0; i < KitWords.size(); ++i)
            if (text.starts_with(KitWords[i]) && text.substr(KitWords[i].size()).starts_with(after))
                return i;
        return SIZE_MAX;
    }
    // [STUDIO] The portrait of a slot, null when unseen.
    static const Portrait* FaceOf(const Snapshot& snap, std::uint32_t slot) {
        for (std::size_t i = 0; snap.island.residents && i < snap.island.residents->size() && i < snap.portraits.size(); ++i)
            if ((*snap.island.residents)[i].slot == slot)
                return snap.portraits[i].get();
        return nullptr;
    }
    static bool Named(const Snapshot& snap, std::uint32_t slot, const std::string& name) { // [JOURNAL]
        const auto at = IndexOf(snap, slot);
        return at != SIZE_MAX && (*snap.island.residents)[at].name == name;
    }
    tlc::ContextPage& Kit(std::size_t i) {
        return i == 0   ? static_cast<tlc::ContextPage&>(build_)  // [BUILD]
               : i == 1 ? static_cast<tlc::ContextPage&>(shop_)   // [SHOP]
               : i == 2 ? static_cast<tlc::ContextPage&>(studio_) // [STUDIO]
               : i == 3 ? static_cast<tlc::ContextPage&>(news_)   // [NEWS]
               : i == 4 ? static_cast<tlc::ContextPage&>(journal_) // [JOURNAL]
               : i == 5 ? static_cast<tlc::ContextPage&>(draw_)   // [DESSIN]
               : i == 6 ? static_cast<tlc::ContextPage&>(mii_)    // [MII]
                        : static_cast<tlc::ContextPage&>(logo_);  // [LOGO]
    }

    // Tick thread. Without a host (an action), what is published is lost: the next tick publishes.
    class KitTick final : public tlc::PageTick {
    public:
        KitTick(Companion& companion, const EdenDsmodHostApi* host, std::size_t kit)
            : c_{companion}, host_{host}, kit_{kit} {
            now = c_.Us(host ? c_.tick_at_ : c_.StartAt());
            shown = c_.page_.value_or(c_.tab_) == tlc::nav::TabCount + kit;
            coming = !shown && c_.kit_next_ == tlc::nav::TabCount + kit;
            art = c_.ready_at_.has_value();
            context = c_.context_;
            if (const auto snap = c_.Current()) {
                generation = snap->generation;
                lang = snap->lang; // [LANG]
                island = c_.ModelsOf(*snap);
                can_build = snap->has_built && c_.build_.Possible();
            }
        }
        void I64(const char* name, std::int64_t value) override {
            if (host_)
                host_->publish_i64(host_->userdata, name, value);
        }
        void F64(const char* name, double value) override {
            if (host_ && host_->publish_f64)
                host_->publish_f64(host_->userdata, name, value);
        }
        void Text(const char* name, const std::string& value) override {
            if (host_)
                host_->publish_text(host_->userdata, name, value.c_str());
        }
        void Alpha(const char* name, int alpha) override {
            if (host_)
                c_.PublishAlpha(*host_, name, alpha);
        }
        void Moving(bool moving) override { c_.Moving(moving && shown); }
        tlc::pad::Driver* Pad() override { return c_.textures_.request ? &c_.go_.driver : nullptr; } // [GO]
        double Value(const char* name) override {
            return host_ && host_->get_f64 ? host_->get_f64(host_->userdata, name, std::nan("")) : std::nan("");
        }
        bool Here(const std::string& key) const override { return c_.CardHere(key); }
        void Same() override { c_.outcome_ = tlc::Outcome::Nothing; } // [SOUND]
        std::string Tag() const override { return c_.EpochTag(); }
        void Open(int page) override { c_.OpenPage(page); }
        void Locate(const tlc::Position& cell) override { c_.Locate(cell); } // [STUDIO]
        bool GoTo(std::uint32_t slot) override { // [JOURNAL]
            const auto snap = c_.Current();
            const auto index = snap ? IndexOf(*snap, slot) : SIZE_MAX;
            if (index == SIZE_MAX)
                return false;
            c_.outcome_ = tlc::Outcome::Moved; // [SOUND]
            return c_.GoTo(*snap, index) || c_.Goto(std::int64_t(index));
        }
        std::uint64_t FaceKey(std::uint32_t slot) const override {           // [STUDIO]
            const auto snap = c_.Current();
            const auto* face = snap ? FaceOf(*snap, slot) : nullptr;
            return face ? std::uint64_t(face->hash) : 0;
        }
        bool Lives(std::uint32_t slot, const std::string& name) const override { // [JOURNAL]
            const auto snap = c_.Current();
            return snap && Named(*snap, slot, name);
        }
        void Wake() override {
            {
                std::scoped_lock lock{c_.mutex_};
                c_.kit_work_[kit_] = true;
            }
            c_.wake_.notify_all();
        }
        void Log(const char* line) override {
            if (host_)
                host_->log(host_->userdata, EDEN_DSMOD_LOG_INFO, line);
        }

    private:
        Companion& c_;
        const EdenDsmodHostApi* host_;
        std::size_t kit_;
    };

    // Asset worker.
    class KitDraw final : public tlc::PageDraw {
    public:
        KitDraw(Companion& companion, const EdenDsmodHostApi& host, const tlc::GameArt& art, const Snapshot* snap, tlc::Lang lang)
            : c_{companion}, host_{host}, art_{art}, snap_{snap}, lang_{lang} {}
        const tlc::GameArt& Art() const override { return art_; }
        tlc::RomReader Rom() const override {
            return [&host = host_](const std::string& path) { return ReadGame(host, path); };
        }
        tlc::IconSource Icons() const override {
            return [&c = c_, &host = host_](const std::string& path, int side) { return c.Icon(host, path, side); };
        }
        std::shared_ptr<const tlc::Catalog> Tables() const override {
            return snap_ ? c_.CatalogFor(host_, snap_->lang) : nullptr; // its language comes from the save
        }
        std::shared_ptr<const tlc::Messages> Words() const override { return c_.ItemWords(host_, lang_); }
        tlc::Lang Language() const override { return lang_; }
        tlc::AstcDecoder Astc() const override { return HostAstc(); }
        tlc::IslandPicture Island() const override { return snap_ ? c_.BareIsland(host_, *snap_) : tlc::IslandPicture{}; }
        const tlc::Picture* Face(std::uint32_t slot) const override { // [STUDIO]
            const auto* face = snap_ ? FaceOf(*snap_, slot) : nullptr;
            return face ? &face->picture : nullptr;
        }
        bool Lives(std::uint32_t slot, const std::string& name) const override { // [JOURNAL]
            return snap_ && Named(*snap_, slot, name);
        }

    private:
        Companion& c_;
        const EdenDsmodHostApi& host_;
        const tlc::GameArt& art_;
        const Snapshot* snap_;
        tlc::Lang lang_;
    };

    // Tick thread. A page that fails publishes nothing more at this tick; the others go on.
    void PublishKits(const EdenDsmodHostApi& host) {
        for (std::size_t i = 0; i < KitWords.size(); ++i) {
            KitTick tick{*this, &host, i};
            try {
                if (tlc::nav::TabCount + i == tlc::nav::Logo) // [LOGO]
                    logo_.Loaded(HomeLoaded()), logo_.Lit(GameDrawn(host)), logo_.Sees(context_.can_see && look_failures_ == 0); // [DEBUT] Sees
                Kit(i).Publish(tick);
                if (tab_ == tlc::nav::Logo && tlc::nav::TabCount + i == tlc::nav::Logo)
                    logo_done_ = logo_.Done(tick), sound_.Logo(logo_.Frame(), tlc::logo::Lands); // [SOUND]
            } catch (const std::exception&) {
                logo_done_ = true;
            }
        }
        const auto ahead = kit_next_ ? Kit(*kit_next_ - tlc::nav::TabCount).Opening() : std::vector<std::string>{};
        char name[16];
        std::size_t n = 0;
        for (const auto& key : ahead)
            if (!key.empty() && n < KitAheadMost) {
                std::snprintf(name, sizeof name, "kit.a%zu", n++);
                host.publish_text(host.userdata, name, key.c_str());
            }
        host.publish_i64(host.userdata, "kit.ahead", std::int64_t(n));
    }

    // [LOGO] The game has drawn its first picture: the host shows the second screen from then on (Route, called by
    // Composite). By its copy; or, when the copy is never found (another size), by its frame rate.
    bool GameDrawn(const EdenDsmodHostApi& host) {
        if (!game_drawn_)
            game_drawn_ = !textures_.request || (host.get_i64 && host.get_i64(host.userdata, "@perf.fps", 0) > 0);
        return game_drawn_;
    }

    // [LOGO] The island's page has all it opens with, or will not have it: the logo need not hide it longer.
    bool HomeLoaded() const {
        const auto snap = Current();
        return ready_at_ && (!snap || snap->terrain.empty() || map_failed_ || map_shown_ == snap->ground_of);
    }

    std::shared_ptr<const Snapshot> Current() const {
        std::scoped_lock lock{mutex_};
        return snapshot_;
    }

    // The page of the residents shows a sheet: the first resident's, when it opens on none. Hosts
    // without the "__page" query keep the page as it is.
    void FollowPage(const EdenDsmodHostApi& host) {
        const char* page = host.get_text ? host.get_text(host.userdata, "__page") : nullptr;
        residents_page_ = page && std::string_view{page} == Pages[ResidentsPage];
        relations_page_ = page && std::string_view{page} == Pages[RelationsPage];
        items_page_ = page && std::string_view{page} == Pages[ItemsPage];
        // C2: the page shown. One turned without us (the first one), unless we are fading out for
        // another, ends our switch and "nav.tab" follows it.
        const auto was = page_;
        page_.reset();
        for (std::size_t i = 0; page && i < Pages.size(); ++i)
            if (std::string_view{page} == Pages[i])
                page_ = i;
        if (page_ && page_ != was && (!tab_switch_ || tab_switch_->in_at) && *page_ != tab_ && !nav_.Asking()) {
            tab_switch_.reset();
            tab_ = *page_;
            nav_.Start(int(tab_));
        }
        if (was == std::size_t(tlc::nav::Logo) && page_ != was && page_ == tab_ && ready_at_)
            ready_at_ = tick_at_; // the first page after the logo comes in
        if (!residents_page_)
            on_residents_ = false;
        else if (!on_residents_)
            on_residents_ = selected_ || wanted_ || Select(0);
    }

    static constexpr const char* WaveKey = "module:tlc:wave:";
    static constexpr const char* EdgeKey = "module:tlc:edge:";
    static constexpr const char* FrameKey = "module:tlc:frame";
    static constexpr const char* ButtonKey = "module:tlc:button:"; // -1 at rest, else the frame; then LangTag
    static constexpr const char* TabKey = "module:tlc:tab:";       // then the page, "on" or "off", LangTag
    static constexpr const char* PlaceKey = "module:tlc:place:";   // E: then the actor, 8 hex digits; "-" and the creation it shows
    static constexpr const char* ShelfKey = "module:tlc:shelf:";     // then the category, then "on" or "off"
    static constexpr const char* ItemsKey = "module:tlc:items:";     // then the category, then a digest
    static constexpr const char* ItemKey = "module:tlc:item:";       // then a digest
    // D2: a thing's card (then the digest of its tile), the card's arrows (0 left, 1 right), and the
    // order's button (then tlc::ItemsSort, as "inv.sort", and LangTag).
    static constexpr const char* CardKey = "module:tlc:card:";
    static constexpr const char* ArrowKey = "module:tlc:arrow:";
    static constexpr const char* SortKey = "module:tlc:sort:";
    // [B] keys of the page of relations
    static constexpr const char* FieldKey = "module:tlc:relfield";

    // [D] keys of the cards and the lists
    static constexpr const char* VeilKey = "module:tlc:veil";           // black, behind every card
    static constexpr const char* CardFrameKey = "module:tlc:cardframe"; // what stays when the things slide

    // [F] keys of the integration
    static constexpr const char* LocateKey = "module:tlc:locate";

    // [WAVE] then the number of an edge, "print" and its number, or "plain"
    static constexpr const char* SwellKey = "module:tlc:swell:";

    // 0.8.0: the bar and the building button
    static constexpr const char* CornerKey = "module:tlc:corner:";
    static constexpr const char* BackKey = "module:tlc:back";
    static constexpr const char* BuildIconKey = "module:tlc:buildicon";
    static constexpr const char* GoKey = "module:tlc:goicon"; // [GO]
    static constexpr const char* MeetKey = "module:tlc:meeticon";
    static constexpr const char* ClothesKey = "module:tlc:clothesicon";
    static constexpr const char* TourKey = "module:tlc:tour:"; // then how many are left
    std::optional<tlc::Picture> InkButton(const EdenDsmodHostApi& host, const tlc::GameArt& art, const char* layout, const char* icon) {
        auto p = tlc::LayoutPictures([&](const std::string& path) { return ReadGame(host, path); }, layout, {icon}, HostAstc(), 76);
        if (!p)
            return std::nullopt;
        auto& px = p->front().rgba;
        for (std::size_t i = 0; i + 3 < px.size(); i += 4)
            px[i] = 0, px[i + 1] = 34, px[i + 2] = 64; // #002240
        return art.IconButton(p->front(), true);
    }

    // [LIGHT] [WALK]
    static constexpr const char* LoadingKey = "module:tlc:loading:";       // then the picture of the loop
    static constexpr const char* TiesTitleKey = "module:tlc:tiestitle:"; // then the language
    static constexpr const char* MiiButtonKey = "module:tlc:sheetbutton:"; // then the language
    static constexpr const char* ReturnKey = "module:tlc:return:";         // as ButtonKey

    // [LANG] The end of the keys of the pictures with words that a save does not change (":" and "ui.lang"). Tick thread.
    tlc::Lang tick_lang_ = tlc::DefaultLang;
    std::string LangTag() const { return ":" + std::to_string(int(tick_lang_)); }

    // Keys that never change with the save: few, and some always on a page (EdgesReady, Arrived).
    static bool FixedKey(std::string_view name) {
        for (const auto* prefix : {
                 WaveKey, EdgeKey, FrameKey, ButtonKey, TabKey, ShelfKey, ArrowKey, SortKey,
                 // [B]
                 FieldKey,

                 // [D]
                 VeilKey, CardFrameKey,

                 // [F]
                 LocateKey, SwellKey,

                 // 0.8.0
                 CornerKey, BackKey, BuildIconKey, GoKey, MeetKey, ClothesKey, TourKey, tlc::thoughts::MarkKey, tlc::signs::SignKey,
                 LoadingKey, MiiButtonKey, TiesTitleKey, ReturnKey,
             })
            if (name.starts_with(prefix))
                return true;
        return false;
    }

    static std::optional<tlc::ByteVector> ReadGame(const EdenDsmodHostApi& host, const std::string& path) {
        if (!host.read_romfs)
            return std::nullopt;
        const auto size = host.read_romfs(host.userdata, path.c_str(), 0, nullptr, 0);
        if (size == 0 || size > MaxGameFile)
            return std::nullopt;
        tlc::ByteVector out(size);
        if (host.read_romfs(host.userdata, path.c_str(), 0, out.data(), size) != size)
            return std::nullopt;
        return out;
    }

    // Opened on the first picture the host asks for; a failure is tried again a few times. [LANG] In the language of the
    // save when it is known; Speak() changes it.
    std::shared_ptr<const tlc::GameArt> Art(const EdenDsmodHostApi& host) {
        std::scoped_lock loading{art_mutex_};
        if (!art_ && art_attempts_ < ArtAttempts && Clock::now() >= art_next_) {
            const auto start = Clock::now();
            const auto now = Current();
            const auto lang = now ? now->lang : tlc::DefaultLang;
            std::shared_ptr<const tlc::GameArt> art;
            std::string missing;
            // The game as it is played, updates and mods included; then the game without them.
            for (const std::string source : {"", "base:"}) {
                try {
                    art = tlc::GameArt::Load([&](const std::string& p) { return ReadGame(host, source + p); }, &missing, lang);
                } catch (const std::exception& e) {
                    missing = e.what();
                }
                if (art)
                    break;
                host.log(host.userdata, EDEN_DSMOD_LOG_WARNING,
                         ("TLC cannot use '" + source + missing + "' of the game").c_str());
            }
            if (art)
                seen_residents_.Open([&](const std::string& p) { return ReadGame(host, p); }); // [SEEN]
            art_ms_ = int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
            art_next_ = Clock::now() + ArtRetry;
            ++art_attempts_;
            std::scoped_lock lock{mutex_};
            if (art) {
                art_ = std::move(art);
                language_.Set(lang, art_->Language());
                if (snapshot_ && snapshot_->lang != art_->Language()) { // a save came meanwhile, or no font for it: again
                    again_ = true;
                    wake_.notify_all();
                }
            }
        }
        return art_;
    }

    tlc::Lang Spoken(const tlc::Island& island) const { // [LANG]
        std::scoped_lock lock{mutex_};
        return language_.For(LanguageBlock::Of(island));
    }

    // Asset worker only. The catalogue once, then the map's floors and icons for the island's floors
    // and objects; again when a save brings new ones. Null: not yet, or never (map_failed_). A key
    // of the previous snapshot (`stale`, still in the host's queue) is drawn with what is loaded:
    // loading for it would load again for the next key of the current one.
    std::shared_ptr<const tlc::MapArt> MapLook(const EdenDsmodHostApi& host, const tlc::Island& island, bool stale) {
        std::scoped_lock loading{map_mutex_};
        if (map_ && (stale || map_->Covers(island)))
            return map_;
        // A failure is tried again a few times, as the catalogue.
        if (map_attempts_ >= ArtAttempts)
            map_failed_ = true;
        if (map_attempts_ >= ArtAttempts || Clock::now() < map_next_)
            return nullptr;
        const auto astc = HostAstc();
        if (!astc.decode) { // the floors' colours are measured on icons the game keeps in ASTC
            map_failed_ = true;
            return nullptr;
        }
        const auto read = [&](const std::string& p) { return ReadGame(host, p); };
        const auto catalog = CatalogFor(host, Spoken(island));
        if (!catalog) {
            map_failed_ = catalog_attempts_ >= ArtAttempts;
            return nullptr;
        }
        const auto start = Clock::now();
        auto map = tlc::MapArt::Load(read, *catalog, astc, island);
        if (!map) {
            ++map_attempts_;
            map_next_ = Clock::now() + ArtRetry;
            map_failed_ = true;
            return nullptr;
        }
        map_attempts_ = 0;
        map_failed_ = false;
        const auto& n = map->Stats();
        char line[160];
        std::snprintf(line, sizeof line,
                      "TLC map: %d of %d floors measured, %d textures, %d edge sets, %d icons for %d objects, markers %d, %d ms",
                      n.floors_measured, n.floors, n.textures, n.edges, n.sprites, n.actors, int(n.markers), MsSince(start));
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
        map_bytes_ = map->Bytes();
        map_ = std::move(map);
        return map_;
    }

    // Asset worker only. The game's tables, read once; a failure is tried again a few times. Null:
    // not yet, or never. In the language of the snapshot; Speak() replaces them when it changes.
    std::shared_ptr<const tlc::Catalog> CatalogFor(const EdenDsmodHostApi& host, tlc::Lang lang) {
        std::scoped_lock loading{catalog_mutex_};
        if (!catalog_ && catalog_attempts_ < ArtAttempts && Clock::now() >= catalog_next_) {
            const auto start = Clock::now();
            std::optional<tlc::Catalog> catalog;
            try {
                catalog = tlc::Catalog::Load([&](const std::string& p) { return ReadGame(host, p); },
                                             CodeOf(lang));
            } catch (const std::exception&) {
            }
            if (catalog) {
                catalog_bytes_ = catalog->Bytes();
                catalog_ = std::make_shared<const tlc::Catalog>(std::move(*catalog));
            }
            catalog_next_ = Clock::now() + ArtRetry;
            ++catalog_attempts_;
            char line[80];
            std::snprintf(line, sizeof line, "TLC catalogue %s in %d ms", catalog_ ? "read" : "unreadable", MsSince(start));
            host.log(host.userdata, catalog_ ? EDEN_DSMOD_LOG_INFO : EDEN_DSMOD_LOG_WARNING, line);
        }
        return catalog_;
    }

    // Asset worker only. An icon of the game at the size a sheet draws it, kept for the next sheets.
    // Without the host's ASTC decoder (not configured yet, or none), nothing is kept.
    std::shared_ptr<const tlc::Picture> Icon(const EdenDsmodHostApi& host, const std::string& path, int side) {
        const auto key = path + "@" + std::to_string(side);
        std::scoped_lock lock{icon_mutex_};
        if (const auto it = icons_.find(key); it != icons_.end()) {
            icon_order_.splice(icon_order_.begin(), icon_order_, it->second.at); // used again
            return it->second.picture;
        }
        const auto astc = HostAstc();
        if (!astc.decode)
            return nullptr;
        std::shared_ptr<const tlc::Picture> out;
        const tlc::CatalogReader read = [&](const std::string& p) { return ReadGame(host, p); };
        std::shared_ptr<const tlc::Catalog> catalog;
        {
            std::scoped_lock loading{catalog_mutex_};
            catalog = catalog_;
        }
        auto pic = tlc::ThingPicture(path, catalog.get(), read, astc, side);
        if (!pic && !catalog)
            return nullptr; // its model could not be looked for: nothing is kept
        if (pic)
            out = std::make_shared<const tlc::Picture>(std::move(*pic));
        // A missing icon is not looked for again. The least recently used go past the bounds.
        icon_order_.push_front(key);
        icons_.emplace(key, CachedIcon{out, icon_order_.begin()});
        icon_bytes_ += out ? out->rgba.size() : 0;
        while (icon_order_.size() > 1 && (icon_order_.size() > MaxIcons || icon_bytes_ > MaxIconBytes)) {
            const auto old = icons_.find(icon_order_.back());
            icon_bytes_ -= old->second.picture ? old->second.picture->rgba.size() : 0;
            icons_.erase(old);
            icon_order_.pop_back();
        }
        return out;
    }

    // Tick thread. Asks for the models of this save's ground, once a first map has been delivered. A
    // render of another ground is stopped: the last save wins.
    // Tick thread, under mutex_: the worker, the first time something is wanted of it.
    bool MapWorker() {
        if (map_worker_.joinable())
            return true;
        if (tick_at_ < models_next_)
            return false;
        try {
            map_worker_ = std::thread{[this] { RunModels(); }};
        } catch (const std::system_error&) {
            models_next_ = tick_at_ + ArtRetry;
            return false;
        }
        return true;
    }
    // [SOUND] Tick thread: the sounds are read once the game's files are open.
    void AskSounds() {
        std::scoped_lock lock{mutex_};
        if (files_host_ && !sounds_asked_ && MapWorker()) {
            sounds_asked_ = true;
            map_wake_.notify_one();
        }
    }
    // Tick thread: the island of this save as its models show it, in the light of the hour, and who walks on it.
    // The worker makes again only what changed.
    void AskModels(const std::shared_ptr<const Snapshot>& snap) {
        const int light = light_.Wanted(); // [LIGHT]
        Digest all;
        all << std::int64_t(snap->ground) << std::int64_t(snap->people) << light;
        for (const auto slot : walk_.Missing()) // [LIVE] more residents than figures: those who are outside first
            all << std::int64_t(slot);
        std::scoped_lock lock{mutex_};
        if (!map_host_ || snap->terrain.empty() || map_wanted_ == all.Value() || tick_at_ < models_next_ || !MapWorker())
            return;
        map_wanted_ = all.Value();
        if (map_doing_ != std::pair{snap->ground, light}) // what is being drawn is not wanted any more
            map_stop_ = true;
        map_job_ = snap;
        map_wake_.notify_one();
    }

    void RunModels() {
#ifdef __linux__
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 10);
#endif
        bool sounds = true;
        for (;;) {
            std::shared_ptr<const Snapshot> snap;
            std::shared_ptr<const tlc::MapGround> ground; // the one on screen, when it can stay
            EdenDsmodHostApi host;
            int light = 0;
            {
                std::unique_lock lock{mutex_};
                map_wake_.wait(lock, [&] { return stop_ || map_job_ || (sounds && sounds_asked_); });
                if (stop_)
                    return;
                if (sounds && sounds_asked_) { // [SOUND] first: the logo has one, and they are short
                    host = *files_host_;
                } else {
                    snap = std::move(map_job_);
                    map_stop_ = false;
                    host = *map_host_; // the asset worker's: files, log, nothing published
                    light = light_.Wanted();
                    map_doing_ = {snap->ground, light};
                    if (models_ && models_of_ == snap->ground && models_light_ == light)
                        ground = models_;
                }
            }
            if (!snap) {
                try {
                    sounds = sound_.Load(host);
                } catch (const std::exception&) {
                    sounds = false; // out of memory: the others stay silent
                }
                continue;
            }
            std::shared_ptr<const tlc::Catalog> catalog;
            {
                std::scoped_lock lock{catalog_mutex_};
                catalog = catalog_; // read for the quick map
            }
            const bool draw = !ground;
            std::shared_ptr<const tlc::living::Cast> cast;
            int cast_ms = 0;
            try {
                const auto astc = HostAstc();
                const tlc::CatalogReader read = [&](const std::string& path) { return ReadGame(host, path); };
                if (draw && catalog && astc.decode) {
                    const auto lit = light_.RunModels(read, light); // [LIGHT]
                    if (auto drawn = tlc::RenderGround(snap->island, *catalog, read, astc, map_stop_, lit))
                        ground = std::make_shared<const tlc::MapGround>(std::move(*drawn));
                }
                if (ground && catalog && !map_stop_) {
                    const auto start = Clock::now();
                    cast = walk_.RunModels(*snap, *catalog, read, astc, light, map_stop_); // [WALK]
                    cast_ms = MsSince(start);
                }
            } catch (const std::exception&) { // out of memory: the quick map stays, or the one there was
            }
            char line[192] = "TLC map models: not drawn, the map stays as it was";
            {
                std::scoped_lock lock{mutex_};
                map_doing_.reset();
                if (map_stop_) // another ground is wanted, whatever came out
                    continue;
                if (draw) {
                    const bool same = models_ && models_of_ == snap->ground; // only its light was to change
                    if (models_of_ != snap->ground || ground)
                        models_attempts_ = 0;
                    models_of_ = snap->ground;
                    if (ground || !same)
                        models_ = ground, models_light_ = light; // null: not for this ground, or not yet
                    models_number_ += ground != nullptr;
                    if (!ground && ++models_attempts_ < ArtAttempts) { // AskModels again, as MapLook
                        map_wanted_.reset();
                        models_next_ = Clock::now() + ArtRetry;
                    }
                }
                if (cast)
                    walk_.Offer(cast); // [WALK] with the ground it was made for
            }
            if (draw && ground) {
                const auto& n = ground->counts;
                std::snprintf(line, sizeof line,
                              "TLC map models: light %d, %d models, %zu triangles, %d textures, load %d ms, shadows %d ms, draw %d ms, "
                              "peak %zu KB",
                              light, n.models, n.triangles, n.textures, n.load_ms, n.shadow_ms, n.draw_ms, n.peak_bytes / 1024);
            }
            if (host.log && draw)
                host.log(host.userdata, ground ? EDEN_DSMOD_LOG_INFO : EDEN_DSMOD_LOG_WARNING, line);
            if (host.log && cast) {
                std::snprintf(line, sizeof line, "TLC walkers: %zu ready, %d drawn in %d ms, %zu KB", cast->costumes.size(), walk_.Drawn(),
                              cast_ms, cast->Bytes() / 1024);
                host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
            }
        }
    }

    // Tick thread. The number of the render of this save's ground, 0 without one.
    int ModelsOf(const Snapshot& snap) const {
        std::scoped_lock lock{mutex_};
        return models_ && models_of_ == snap.ground ? models_number_ : 0;
    }
    // A key of the map, or of the part around a house, with the render it is cut from.
    static std::string MapKey(const std::string& key, int models) {
        return models && !key.empty() ? key + ModelsTag + std::to_string(models) : key;
    }
    // The island's map: from its models once they are drawn; until then the quick one, or, after a save
    // that changed the ground, the map of models that was there (a few seconds late, rather than a flash);
    // never that of another island.
    std::string IslandMap(const Snapshot& snap) {
        if (models_island_ != snap.island.name) {
            models_island_ = snap.island.name;
            models_key_.clear();
        }
        if (const int models = ModelsOf(snap)) {
            auto key = MapKey(snap.terrain, models);
            if (const auto number = walk_.walk.Number()) // [WALK] without the markers of those who walk
                key += "." + std::to_string(number);
            // [LIGHT] Another light, and the figures in it are on their way: both at once, or the map after a while.
            const bool waits = walk_.walk.Changing() && Shown(0) && !models_key_.empty() && models_key_ != key;
            if (!waits)
                cast_since_.reset();
            else if (!cast_since_)
                cast_since_ = tick_at_;
            if (!waits || tick_at_ - *cast_since_ >= CastWait)
                models_key_ = std::move(key);
            return models_key_;
        }
        std::scoped_lock lock{mutex_};
        if (models_of_ == snap.ground) // cannot be drawn
            models_key_.clear();
        return models_key_.empty() ? snap.terrain : models_key_;
    }

    // [WALK] The number of the cast a key of the map leaves out, 0: none.
    static std::uint32_t WalkNumber(std::string_view key) {
        const auto tag = key.find(ModelsTag);
        const auto dot = tag == key.npos ? tag : key.find('.', tag);
        return dot == key.npos ? 0 : std::uint32_t(std::strtoul(std::string{key.substr(dot + 1)}.c_str(), nullptr, 10));
    }
    // Who has no marker over their house: those who are out. By place in Island::residents.
    static std::vector<bool> Away(const tlc::Island& island, const std::vector<std::uint32_t>& outside) {
        std::vector<bool> out;
        if (!outside.empty() && island.residents)
            for (const auto& r : *island.residents)
                out.push_back(std::ranges::find(outside, r.slot) != outside.end());
        return out;
    }

    // Asset worker only. The whole island, or the part around a resident's house for a sheet. `models`:
    // the key says it shows the game's models, if their render is still that of this ground.
    std::optional<tlc::Picture> DrawMap(const EdenDsmodHostApi& host, const Snapshot& snap, std::size_t resident,
                                        bool stale, bool models, std::uint32_t walk, std::size_t size = 0) {
        std::shared_ptr<const tlc::MapGround> ground;
        if (std::scoped_lock lock{mutex_}; models && models_of_ == snap.ground)
            ground = models_;
        const auto look = MapLook(host, snap.island, stale);
        if (!look)
            return std::nullopt;
        const auto start = Clock::now();
        std::vector<const tlc::Picture*> faces;
        for (const auto& p : snap.portraits)
            faces.push_back(p ? &p->picture : nullptr);
        auto view = tlc::PageView();
        if (resident != SIZE_MAX) {
            const auto& house = (*snap.island.residents)[resident].house;
            if (!house)
                return std::nullopt;
            view = size == 0 ? tlc::HouseView(*house, HomeWidth, HomeHeight, HomeCellPx)
                             : tlc::HouseView(*house, tlc::GameArt::VisitMapWidth, // [SEEN]
                                              size == 1 ? tlc::GameArt::VisitMapHeight : tlc::GameArt::VisitMapTall,
                                              size == 1 ? VisitCellPx : VisitTallCellPx);
        }
        auto pic = look->Draw(snap.island, faces, view, ground.get(), Away(snap.island, walk_.walk.Out(walk))); // [WALK]
        if (resident == SIZE_MAX) {
            char line[64];
            std::snprintf(line, sizeof line, "TLC map drawn in %d ms, models %d", MsSince(start), int(ground != nullptr));
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
        }
        return pic;
    }

    // Asset worker only. The island of a save without its balloons, for the building page (PageDraw::Island).
    tlc::IslandPicture BareIsland(const EdenDsmodHostApi& host, const Snapshot& snap) {
        constexpr float Cell = tlc::MapCellPx;
        {
            std::scoped_lock lock{mutex_};
            if (models_ && models_of_ == snap.ground) {
                bare_.reset();
                return {{models_, &models_->picture}, 0, 0, Cell};
            }
        }
        if (!bare_ || bare_of_ != snap.generation) {
            const auto look = MapLook(host, snap.island, false);
            if (!look)
                return {};
            auto island = snap.island;
            island.residents.reset(); // their houses carry the balloons
            bare_ = std::make_shared<const tlc::Picture>(look->Draw(island, {}, {}));
            bare_of_ = snap.generation;
        }
        return {bare_, 0, 0, Cell};
    }

    // Asset worker only. What the player has, for the save on screen: read again for a new save, or
    // once the game's tables could be read. Null: no save yet.
    std::shared_ptr<const Stock> StockFor(const EdenDsmodHostApi& host, const Snapshot& snap) {
        std::scoped_lock building{stock_mutex_};
        const auto catalog = CatalogFor(host, snap.lang);
        const int attempts = catalog_attempts_;
        {
            std::scoped_lock lock{mutex_};
            if (stock_ && stock_->generation == snap.generation && stock_->things == snap.things && stock_->catalog_attempts == attempts)
                return stock_;
        }
        if (!snap.player)
            return nullptr;
        auto stock = std::make_shared<Stock>();
        stock->generation = snap.generation, stock->things = snap.things;
        stock->catalog_attempts = attempts;
        if (const auto player = tlc::SaveContainer::Parse(*snap.player)) {
            for (std::size_t s = 0; s < tlc::ItemsShelfCount; ++s) {
                const auto owned = tlc::Owned(*player, catalog.get(), tlc::ItemsShelf(s));
                if (!owned)
                    continue;
                auto& keys = stock->keys[s].emplace();
                for (const auto& item : *owned) {
                    Digest d;
                    d << std::int64_t(snap.lang) << std::int64_t(s) << std::int64_t(item.name.has_value()) << item.name.value_or("") << item.icon << std::int64_t(item.count)
                      << std::int64_t(item.fresh) << std::int64_t(item.caption.has_value())
                      << item.caption.value_or("") // D2: the card shows it
                      << std::int64_t(tlc::ShownPrice(item).value_or(-1)); // [SHOP] and its price
                    stock->priced[s] |= tlc::ShownPrice(item).has_value();
                    keys.push_back(d.Key("item"));
                    stock->items.emplace(keys.back(), item);
                }
                for (std::size_t k = 0; k < tlc::ItemsSortCount; ++k) { // D2: every order, here
                    auto& sorted = stock->sorted[s][k];
                    for (const auto at : tlc::SortedOrder(*owned, tlc::ItemsSort(k), snap.lang))
                        sorted.push_back(keys[at]);
                }
            }
        }
        std::scoped_lock lock{mutex_};
        stock_ = std::move(stock);
        return stock_;
    }

    // Asset worker only. The paper of one category, with what to say when it shows nothing.
    std::optional<tlc::Picture> DrawShelf(const EdenDsmodHostApi& host, const tlc::GameArt& art, const Snapshot& snap,
                                          const std::string& name) {
        const auto shelf = NumberAfter(name.substr(0, name.rfind(':')), ItemsKey);
        if (!shelf || *shelf >= tlc::ItemsShelfCount)
            return std::nullopt;
        const auto stock = StockFor(host, snap);
        if (!stock)
            return std::nullopt;
        const auto& keys = stock->keys[*shelf];
        using tlc::Word;
        const char* message = keys && keys->empty() ? Say(snap.lang, Word::NothingInStock)
                              : keys || *shelf == std::size_t(tlc::ItemsShelf::Creations)
                                  ? "" // the creations have their own page
                                  : Say(snap.lang, Word::ShelfUnreadable);
        return art.ItemsPaper(tlc::ItemsShelf(*shelf), Say(snap.lang, After(Word::ShelfFood, *shelf)), message);
    }

    std::optional<tlc::Picture> DrawItem(const EdenDsmodHostApi& host, const tlc::GameArt& art, const Snapshot& snap,
                                         const std::string& name) {
        const auto stock = StockFor(host, snap);
        const auto item = stock ? stock->items.find(name) : decltype(stock->items.find(name)){};
        if (!stock || item == stock->items.end())
            return std::nullopt;
        const tlc::IconSource icons = [&](const std::string& path, int side) { return Icon(host, path, side); };
        return art.ItemTile(item->second, icons);
    }

    // --- D2 : fiche d'objet, tri et flèches ---
    // Asset worker only. The card of one thing: its key is the tile's key under CardKey.
    std::optional<tlc::Picture> DrawCard(const EdenDsmodHostApi& host, const tlc::GameArt& art, const Snapshot& snap,
                                         const std::string& name) {
        const auto stock = StockFor(host, snap);
        const auto item = stock ? stock->items.find(ItemKey + name.substr(std::strlen(CardKey)))
                                : decltype(stock->items.find(name)){};
        if (!stock || item == stock->items.end())
            return std::nullopt;
        const tlc::IconSource icons = [&](const std::string& path, int side) { return Icon(host, path, side); };
        // No "gift ideas" yet: the faces of those who like it come with the tastes they have shown (D11).
        return art.ItemCard(item->second, icons, {});
    }

    // Asset worker only. The game's words in one language, read once.
    std::shared_ptr<const tlc::Messages> ItemWords(const EdenDsmodHostApi& host, tlc::Lang lang) {
        std::scoped_lock loading{art_mutex_};
        if (!words_ || words_language_ != lang) {
            std::string from;
            words_ = std::make_shared<const tlc::Messages>(tlc::GameArt::LoadWords(
                [&](const std::string& p) { return ReadGame(host, p); }, CodeOf(lang), &from));
            words_language_ = lang;
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO,
                     ("TLC words: " + std::to_string(words_->size()) + " from '" + from + "'").c_str());
        }
        return words_;
    }

    static std::string CardKeyOf(const std::string& item_key) {
        return CardKey + item_key.substr(std::strlen(ItemKey));
    }

public: // actions of the manifest (OnAction), serialized with Sample()
    // The thing's card, over the page: opened by a tile (its place in the order shown), stepped by
    // the arrows, closed by the veil, by an order, by another category or by another page.
    bool ItemOpen(std::int64_t index) {
        if (!items_page_ || index < 0 || std::uint64_t(index) >= items_count_ || !ShowItem(std::size_t(index)))
            return false;
        item_way_ = 1;
        item_veil_.Enter(Us(StartAt()), tlc::motion::Veil); // now; the card, once its picture is here
        return true;
    }
    bool ItemClose() {
        LeaveItem();
        return true;
    }
    // The card's contents slide to the next thing (PublishItemCard).
    bool ItemStep(std::int64_t step) {
        if (!item_card_ || (step != 1 && step != -1))
            return false;
        const auto to = std::int64_t(*item_card_) + step;
        if (to < 0 || std::uint64_t(to) >= items_count_ || !ShowItem(std::size_t(to)))
            return false;
        item_way_ = int(step);
        return true;
    }
    // The next order of Common_Footer_00, then the save's own order again. Menu_Item_00 ListSortOut and
    // ListSortIn have the opacities of its ListSwitch: the things change places once they are gone, as
    // for a category. Their scale (2 %) is left out: the host cannot scale a list as one.
    bool ItemsSort() {
        items_sort_next_ = tlc::ItemsSort((std::size_t(items_sort_next_) + 1) % tlc::ItemsSortCount);
        const std::size_t shelf = shelf_switch_ && !shelf_switch_->in_at ? shelf_switch_->to : shelf_;
        while (!SortOffered(shelf)) // [SHOP] no price there: not an order. [LANG] nor by name in Chinese
            items_sort_next_ = tlc::ItemsSort((std::size_t(items_sort_next_) + 1) % tlc::ItemsSortCount);
        LeaveItem();
        if (!items_page_ || tab_switch_)
            items_sort_ = items_sort_next_;
        else
            StartSwitch(shelf_switch_, shelf_switch_ && !shelf_switch_->in_at ? shelf_switch_->to : shelf_,
                        tlc::fx::ItemsOut, tlc::fx::ItemsIn);
        return true;
    }

private:
    // [SHOP] Something on that shelf has a price that may be shown (tlc::ShownPrice).
    bool ShelfPriced(std::size_t shelf) const {
        std::scoped_lock lock{mutex_};
        return stock_ && stock_->priced[shelf];
    }
    bool SortOffered(std::size_t shelf) const {
        const auto snap = Current();
        return (!tlc::ByPrice(items_sort_next_) || ShelfPriced(shelf)) &&
               tlc::SortOffered(items_sort_next_, snap ? snap->lang : tlc::DefaultLang);
    }
    // The thing the card is for, by its place in the list on screen.
    bool ShowItem(std::size_t at) {
        if (!item_card_stock_)
            return false;
        const auto& keys = item_card_stock_->sorted[shelf_][std::size_t(items_sort_)];
        if (at >= keys.size())
            return false;
        item_card_ = at;
        item_card_shelf_ = shelf_;
        item_card_sort_ = items_sort_;
        item_card_key_ = keys[at];
        Renew(item_tag_, CardKeyOf(item_card_key_));
        return true;
    }
    void LeaveItem() {
        item_card_.reset();
        item_veil_.Leave(Us(StartAt()), tlc::motion::Veil);
        item_box_.Leave(Us(StartAt()), tlc::motion::CardAlpha);
    }
    void ShutItem() { // with its page
        item_card_.reset();
        item_veil_ = item_box_ = {};
        item_slide_.reset();
        item_arrows_ = {};
    }

    // Tick thread: the card of a thing (Menu_ItemBookInfo_00). The veil comes on the tap, the card once
    // its picture is here. The next thing slides in the card, which stays: the old one goes out in 4
    // frames, the new one comes in once it is here. Closing plays Out with the thing still in it.
    void PublishItemCard(const EdenDsmodHostApi& host, const Snapshot& snap, const std::shared_ptr<const Stock>& stock,
                         const std::vector<std::string>* keys, std::size_t count) {
        using namespace tlc::motion;
        void* u = host.userdata;
        const auto now = Us(tick_at_);
        // A new stock or another order keeps it open on the same thing, wherever it is now; gone or
        // changed, it closes.
        if (item_card_ && (stock != item_card_stock_ || items_sort_ != item_card_sort_)) {
            const auto end = keys ? keys->begin() + std::ptrdiff_t(count) : decltype(keys->begin()){};
            const auto it = keys ? std::find(keys->begin(), end, item_card_key_) : end;
            if (keys && it != end)
                item_card_ = std::size_t(it - keys->begin());
            else
                LeaveItem();
        }
        item_card_stock_ = stock;
        item_card_sort_ = items_sort_;
        if (item_card_ && (item_card_shelf_ != shelf_ || *item_card_ >= count))
            LeaveItem();

        item_veil_.Step(now, Veil);
        item_box_.Step(now, CardAlpha);
        if (!item_box_.Drawn())
            item_slide_.reset();
        const bool here = item_card_ && CardHere(CardKeyOf(item_card_key_) + item_tag_);
        if (item_slide_ && !item_slide_->in_at && FramesSince(item_slide_->out_at) >= Last(SlideOut) && here) {
            item_shown_ = item_card_key_; // nothing is drawn: the contents change
            item_shown_tag_ = item_tag_;
            item_slide_ = Slide{item_way_, item_slide_->out_at, tick_at_};
        }
        if (item_slide_ && item_slide_->in_at && FramesSince(*item_slide_->in_at) >= Last(SlideIn))
            item_slide_.reset();
        if (item_card_ && !item_box_.Drawn()) {
            if (here) {
                item_shown_ = item_card_key_;
                item_shown_tag_ = item_tag_;
                item_box_.Enter(now, CardAlpha);
            }
        } else if (item_card_ && !item_slide_) {
            if (item_shown_ == item_card_key_)
                Return(item_box_, CardAlpha);
            else if (item_box_.Live())
                item_slide_ = Slide{item_way_, tick_at_, std::nullopt};
        }

        const bool drawn = item_veil_.Drawn() || item_box_.Drawn();
        if (!drawn)
            item_arrows_ = {};
        for (std::size_t k = 0; item_card_ && k < item_arrows_.size(); ++k) {
            auto& arrow = item_arrows_[k];
            const bool more = k == 0 ? *item_card_ > 0 : *item_card_ + 1 < count;
            if (arrow.on && !more)
                arrow.off_at = tick_at_;
            arrow.on = more;
        }
        int x = 0, body = 255;
        if (item_slide_) {
            const bool in = item_slide_->in_at.has_value();
            const int f = FramesSince(in ? *item_slide_->in_at : item_slide_->out_at);
            x = item_slide_->way * Round(At(in ? Curve{SlideInX} : Curve{SlideOutX}, f) * SlideWidth / 100.);
            body = At(in ? Curve{SlideIn} : Curve{SlideOut}, f);
            Moving(in || f <= Last(SlideOut));
        }
        const auto box = std::uint8_t(item_box_.Value(now, CardAlpha));
        host.publish_i64(u, "inv.has_card", drawn);
        host.publish_i64(u, "inv.card_live", item_card_.has_value());
        host.publish_i64(u, "inv.card_s", item_box_.Value(now, CardScale));
        host.publish_i64(u, "inv.card_dx", x);
        PublishAlpha(host, "inv.veil", item_veil_.Value(now, Veil));
        PublishAlpha(host, "inv.card_fx", box);
        PublishAlpha(host, "inv.body_fx", tlc::fx::Mul(box, std::uint8_t(body)));
        if (item_box_.Drawn())
            host.publish_text(u, "inv.card", (CardKeyOf(item_shown_) + item_shown_tag_).c_str());
        // The button that shows it on the map: it goes with the contents, when the thing is placed.
        const auto actor = item_box_.Drawn() ? ItemActor() : 0;
        const bool placed = actor && snap.island.placed && CardHere(LocateKey) &&
                            std::ranges::find(*snap.island.placed, actor, &tlc::PlacedObject::actor) != snap.island.placed->end();
        host.publish_i64(u, "inv.can_locate", placed);
        PublishCardButton(host, "inv.locate_s", "inv.locate_dx", "inv.locate_dy", Button::LocateIt, item_box_.Value(now, CardScale), x);
        host.publish_i64(u, "inv.locate_live", placed && item_card_ && item_shown_ == item_card_key_);
        for (std::size_t k = 0; k < item_arrows_.size(); ++k) {
            const auto& arrow = item_arrows_[k];
            const int f = arrow.off_at ? FramesSince(*arrow.off_at) : Last(ArrowInvalid);
            const int alpha = arrow.on ? 255 : At(ArrowInvalid, f); // Common_ArrowPage_00 Valid: at once
            Moving(!arrow.on && f < Last(ArrowInvalid));
            PublishAlpha(host, k ? "inv.right_fx" : "inv.left_fx", tlc::fx::Mul(box, std::uint8_t(alpha)));
            if (alpha > 0)
                host.publish_text(u, k ? "inv.arrow_right" : "inv.arrow_left", (ArrowKey + std::to_string(k)).c_str());
        }
        if (item_card_) { // drawn ahead: the one asked for, then its neighbours
            const auto at = *item_card_;
            host.publish_text(u, "inv.card_want", (CardKeyOf(item_card_key_) + item_tag_).c_str());
            if (at + 1 < count)
                host.publish_text(u, "inv.card_next", (CardKeyOf((*keys)[at + 1]) + item_tag_).c_str());
            if (at > 0)
                host.publish_text(u, "inv.card_prev", (CardKeyOf((*keys)[at - 1]) + item_tag_).c_str());
        }
        Moving(item_veil_.Moving() || item_box_.Moving());
    }

    // --- fin D2 ---

    // The icons of the categories: the one asked for is pressed, and lights in the middle of it.
    void PublishShelves(const EdenDsmodHostApi& host) {
        using namespace tlc::motion;
        const int f = shelf_press_ ? FramesSince(shelf_press_->at) : Last(ShelfPress);
        if (f >= ShelfLights)
            shelf_lit_ = shelf_switch_ ? shelf_switch_->to : shelf_;
        if (f >= Last(ShelfPress))
            shelf_press_.reset();
        Moving(shelf_press_.has_value());
        char name[16], key[32];
        for (std::size_t k = 0; k < tlc::ItemsShelfCount; ++k) {
            std::snprintf(name, sizeof name, "shelf%zu.src", k);
            std::snprintf(key, sizeof key, "%s%zu:%s", ShelfKey, k, k == shelf_lit_ ? "on" : "off");
            host.publish_text(host.userdata, name, key);
            std::snprintf(name, sizeof name, "shelf%zu.s", k);
            host.publish_i64(host.userdata, name, shelf_press_ && shelf_press_->to == k ? At(ShelfPress, f) : 1000);
        }
    }

    // The page of things: the categories, the paper of the chosen one, and what is in stock once
    // the asset worker has read it (the paper's picture asks for it), in the chosen order.
    void PublishItems(const EdenDsmodHostApi& host, const Snapshot& snap) {
        void* u = host.userdata;
        Digest paper;
        paper << std::int64_t(snap.lang) << std::int64_t(snap.generation) << std::int64_t(snap.things) << std::int64_t(catalog_attempts_.load());
        host.publish_i64(u, "inv.shelf", std::int64_t(shelf_));
        PublishShelves(host); // C2: the new category at once
        host.publish_text(u, "inv.paper", paper.Key(("items:" + std::to_string(shelf_)).c_str()).c_str());
        if (!tlc::SortOffered(items_sort_next_, snap.lang))
            items_sort_next_ = tlc::ItemsSort::Save; // [LANG] the save speaks another language now
        if (!shelf_switch_ || shelf_switch_->in_at)
            items_sort_ = items_sort_next_; // the list is empty: the things change places
        host.publish_i64(u, "inv.sort", std::int64_t(items_sort_next_)); // at once, as the category
        host.publish_text(u, "inv.sort_src", (SortKey + std::to_string(int(items_sort_next_)) + LangTag()).c_str());
        std::shared_ptr<const Stock> stock;
        {
            std::scoped_lock lock{mutex_};
            stock = stock_;
        }
        // The stock of the previous save stays until the paper of the new one asks for its own.
        const auto* keys = stock && stock->keys[shelf_] ? &stock->sorted[shelf_][std::size_t(items_sort_)] : nullptr;
        const auto count = keys ? std::min(keys->size(), MaxItems) : 0;
        items_count_ = count;
        host.publish_i64(u, "inv.count", std::int64_t(count));
        if (keys) // never a copy of the list: this runs at every tick
            PublishCards(host, "inv.t%zu", *keys, count);
        PublishItemCard(host, snap, stock, keys, count); // D2
    }

    // --- The page of relations ---
    // What is published as "rel.graph": who is in the middle, the pictures, the faces around.
    struct Web {
        std::uint32_t slot;
        std::string graph, colours;
        tlc::RelationLayout layout;
        std::vector<std::uint32_t> ties; // slots, as layout.around
    };
    // A face on its way from one place to another, in the picture; drawn at the size it arrives with.
    struct Hero {
        std::string key;
        tlc::RelationNode from, to;
    };
    // Another resident takes the middle. One of those around: the two faces glide over 20 frames
    // (Island_RelationGraph_01 SizeChange) while the web goes and comes back; else the web goes and
    // comes back alone (Island_RelationGraphMulti_00 OutRG, InRG). The web changes while it is invisible,
    // and comes back once the host has it.
    struct Recentre {
        std::uint32_t to;
        Clock::time_point at;
        bool turned = false;                      // the new web is published
        int ready = 0;                            // frame from which it may come in
        bool late = false;                        // it was not here then
        std::optional<Clock::time_point> in_at{}; // it comes in
        std::vector<Hero> heroes{};               // who takes the middle, who leaves it if still around
    };

    // Actions: the middle and the pair as asked; what is drawn follows (PublishRelations).
    void ClosePair() {
        if (pair_)
            closed_at_ = StartAt();
        pair_.reset();
        card_.Leave(Us(StartAt()), tlc::motion::PairAlpha);
    }
    void Recenter(std::uint32_t slot) {
        ClosePair();
        late_tap_.reset(); // it was for the web that was coming
        if (focus_ != slot)
            focus_at_ = StartAt();
        focus_ = slot;
    }

    // The host has that picture (none asked for: it does).
    bool Here(const std::string& key) const {
        std::scoped_lock lock{mutex_};
        const auto it = delivered_.find(key);
        return key.empty() || (it != delivered_.end() && Clock::now() - it->second.time >= PictureSettle);
    }
    static std::size_t TieIndex(const std::vector<std::uint32_t>& ties, std::uint32_t slot) {
        const auto it = std::ranges::find(ties, slot);
        return it == ties.end() ? SIZE_MAX : std::size_t(it - ties.begin());
    }

    // How far down the web is: in the middle of the field, or over the card (relations.h).
    int RestOf(const tlc::RelationLayout& layout) const {
        return layout.docked && !lifted_ ? tlc::DockedRise : 0;
    }
    int RiseAt(Clock::time_point now) const {
        const int part = tlc::motion::At(tlc::RelationRise, tlc::motion::FramesOf(now - rise_at_));
        return rise_from_ + int(std::lround((rise_to_ - rise_from_) * part / 1000.0));
    }
    void SetWeb(const ResidentKeys& keys, std::uint32_t slot) {
        web_ = Web{slot, keys.graph, keys.colours, keys.layout, keys.ties};
        pair_tag_ = EpochTag();
        web_old_.reset();
    }
    // The web at once, where it rests; from nothing when the host does not have it yet.
    void OpenWeb(const ResidentKeys& keys, std::uint32_t slot) {
        SetWeb(keys, slot);
        rise_from_ = rise_to_ = RestOf(web_->layout);
        recentre_.reset();
        late_tap_.reset();
        focus_at_.reset();
        if (!Here(web_->graph) || !Here(web_->colours))
            recentre_ = Recentre{slot, tick_at_, true};
    }
    // Another page: what was moving has ended.
    void LeaveRelations() {
        if (recentre_ || (web_ && focus_ != web_->slot))
            web_.reset();
        web_ready_ = false;
        web_old_.reset();
        late_tap_.reset();
        if (!card_.Live())
            card_.state = tlc::motion::Card::Shut;
        rise_from_ = rise_to_;
        if (!pair_)
            chosen_.reset();
    }

    // Draws in advance what the player may ask for next: the chosen face first, then those around (the
    // rings of the choice and the faces that glide), their cards, and other graphs: the rows above and
    // below in the list, the residents around, two rows away (ours). The host has one queue of pictures
    // that it never empties of stale requests (docs/ARCHITECTURE.md): nothing but what is asked for now
    // until the web is here, then the next ones as the previous ones arrive.
    void PublishAhead(const EdenDsmodHostApi& host, const Snapshot& snap, std::size_t centre) {
        const auto& residents = snap.residents;
        const auto& keys = residents[centre];
        std::array<std::pair<const std::string*, int>, MaxAhead> ahead{};
        std::size_t count = 0;
        const auto offer = [&](const std::string& key, int weight = AheadWeight) {
            if (count < MaxAhead && !key.empty())
                ahead[count++] = {&key, weight};
        };
        std::array<std::string, PairsAhead + 1> cards; // with their epoch; the open one last
        const auto faces = [&](std::size_t k) {
            offer(keys.chosen[k], 1);
            if (const auto other = IndexOf(snap, keys.ties[k]); other != SIZE_MAX) {
                offer(residents[other].middle, 1);
                if (const auto back = TieIndex(residents[other].ties, web_->slot); back != SIZE_MAX)
                    offer(residents[other].around[back], 1);
            }
        };
        offer(keys.graph); // a new save: the old one stays until this one is here
        offer(keys.colours);
        const auto open = pair_ ? TieIndex(keys.ties, *pair_) : SIZE_MAX;
        if (open != SIZE_MAX) {
            offer(cards[PairsAhead] = keys.pairs[open] + pair_tag_);
            faces(open);
        }
        const auto graph = [&](std::size_t i) {
            if (i >= residents.size() || i == centre || residents[i].graph.empty())
                return false;
            offer(residents[i].graph);
            offer(residents[i].colours);
            return true;
        };
        if (web_->slot != *focus_)
            graph(IndexOf(snap, focus_));
        const auto now = count;
        if (open != SIZE_MAX)
            graph(IndexOf(snap, *pair_));
        for (std::size_t k = 0; k < std::min(keys.ties.size(), FacesAhead); ++k)
            faces(k);
        for (std::size_t k = 0; k < std::min(keys.pairs.size(), PairsAhead); ++k)
            offer(cards[k] = keys.pairs[k] + pair_tag_);
        std::size_t graphs = 0;
        const auto next = [&](std::size_t i) { graphs += graphs < GraphsAhead && graph(i); };
        next(centre + 1);
        next(centre - 1); // SIZE_MAX at the top: refused
        for (const auto slot : keys.ties)
            next(IndexOf(snap, slot));
        next(centre + 2);
        next(centre - 2);
        std::size_t shown = 0;
        {
            std::scoped_lock lock{mutex_};
            const auto last = delivered_.contains(keys.graph) ? count : now;
            for (int waiting = 0; shown < last && waiting < AheadWeight; ++shown)
                waiting += delivered_.contains(*ahead[shown].first) ? 0 : ahead[shown].second;
        }
        void* u = host.userdata;
        char name[16];
        for (std::size_t j = 0; j < shown; ++j) {
            std::snprintf(name, sizeof name, "rel.g%zu", j);
            host.publish_text(u, name, ahead[j].first->c_str());
        }
        host.publish_i64(u, "rel.ahead", std::int64_t(shown));
    }

    // Starts towards focus_, from the web on screen.
    void StartRecentre(const Snapshot& snap, std::size_t to) {
        const auto& next = snap.residents[to];
        Recentre r{*focus_, focus_at_.value_or(tick_at_)};
        lifted_ = false;
        const int now = rise_from_ = rise_to_ = RiseAt(tick_at_); // where it is, until it is gone
        const auto around = TieIndex(web_->ties, *focus_), back = TieIndex(next.ties, web_->slot);
        if (around != SIZE_MAX && Here(next.middle) && (back == SIZE_MAX || Here(next.around[back]))) {
            const auto at = [](tlc::RelationNode n, int down) {
                n.y += float(down);
                return n;
            };
            const int then = RestOf(next.layout);
            r.heroes.push_back({next.middle, at(web_->layout.around[around], now), at(next.layout.middle, then)});
            if (back != SIZE_MAX)
                r.heroes.push_back({next.around[back], at(web_->layout.middle, now), at(next.layout.around[back], then)});
        }
        r.ready = r.heroes.empty() ? tlc::motion::Last(tlc::motion::GraphOut) : NameInStart;
        recentre_ = std::move(r);
    }
    static constexpr int NameInStart = tlc::motion::Last(tlc::motion::NameIn) - tlc::motion::Last(tlc::motion::PosOut);

    // Where the change of web is; returns the opacity of the web.
    int StepRecentre(const Snapshot& snap, std::size_t to) {
        using namespace tlc::motion;
        auto& r = *recentre_;
        const bool glide = !r.heroes.empty();
        const Curve out = glide ? Curve{PosOut} : Curve{GraphOut};
        const Curve in = glide ? Curve{NameIn}.subspan(std::size_t(NameInStart)) : Curve{GraphIn};
        const int frame = FramesSince(r.at);
        if (!r.turned && frame >= Last(out)) { // nothing of the old web is left
            SetWeb(snap.residents[IndexOf(snap, r.to)], r.to);
            rise_from_ = rise_to_ = RestOf(web_->layout);
            r.turned = true;
            Moving();
            return 0; // always once without any, even after a tick that came very late
        }
        if (r.turned && !r.in_at && frame >= r.ready) {
            const bool here = Here(web_->graph) && Here(web_->colours);
            if (!here && web_->slot != *focus_) { // someone else meanwhile: straight to them
                SetWeb(snap.residents[to], *focus_);
                rise_from_ = rise_to_ = RestOf(web_->layout);
                r = Recentre{*focus_, tick_at_, true};
                return 0;
            }
            if (here || tick_at_ - r.at >= PictureWait)
                r.in_at = r.late ? tick_at_ : r.at + std::chrono::microseconds(FrameStart(r.ready));
            r.late = true;
        }
        Moving(!r.turned || r.in_at || frame <= (glide ? Last(Glide) : r.ready));
        if (!r.turned)
            return At(out, frame);
        if (!r.in_at)
            return 0;
        const int shown = FramesSince(*r.in_at);
        if (shown >= Last(in))
            recentre_.reset();
        return At(in, shown);
    }

    static constexpr int FaceHalf = tlc::RelationFaceSide / 2; // a face is placed by its corner
    void PublishHeroes(const EdenDsmodHostApi& host) {
        void* u = host.userdata;
        const std::size_t count = recentre_ ? recentre_->heroes.size() : 0;
        const double part = count ? tlc::motion::At(tlc::motion::Glide, FramesSince(recentre_->at)) / 1000.0 : 0;
        char name[16];
        for (std::size_t i = 0; i < 2; ++i) {
            const auto publish = [&](const char* what, double v) {
                std::snprintf(name, sizeof name, "rel.h%zu%s", i, what);
                host.publish_i64(u, name, std::lround(v));
            };
            publish("", i < count);
            if (i >= count)
                continue;
            const auto& h = recentre_->heroes[i];
            const auto mix = [&](float a, float b) { return a + (b - a) * part; };
            publish("x", mix(h.from.x, h.to.x) - FaceHalf);
            publish("y", mix(h.from.y, h.to.y) - FaceHalf);
            publish("s", 1000 * mix(h.from.diameter, h.to.diameter) / h.to.diameter);
            std::snprintf(name, sizeof name, "rel.hero%zu", i);
            host.publish_text(u, name, h.key.c_str());
        }
        PublishAlpha(host, "rel.hero_fx", count ? 255 : 0);
    }

    // The card of the pair: it comes in once the host has it; another pair: it leaves, changes, comes
    // back at the same place. The web goes up with it, and down again.
    void PublishPair(const EdenDsmodHostApi& host, const ResidentKeys& keys) {
        using namespace tlc::motion;
        void* u = host.userdata;
        const auto now = Us(tick_at_);
        card_.Step(now, PairAlpha);
        const auto open = pair_ && !recentre_ ? TieIndex(keys.ties, *pair_) : SIZE_MAX;
        if (open != SIZE_MAX) {
            const auto key = keys.pairs[open] + pair_tag_;
            const bool same = card_slot_ == *pair_, here = Here(key);
            if (card_.Drawn() && !same)
                card_.Leave(now, PairAlpha);
            if (!card_.Drawn() && here) {
                card_slot_ = *pair_;
                card_on_top_ = !web_->layout.docked && web_->layout.around[TieIndex(web_->ties, *pair_)].y >
                                                           tlc::FieldY + tlc::FieldHeight / 2;
                card_key_ = key;
                card_.Enter(now, PairAlpha);
            } else if (card_.Drawn() && same) {
                if (here) // a new save
                    card_key_ = key;
                card_.Enter(now, PairAlpha);
            }
        }
        Moving(card_.Moving());
        host.publish_i64(u, "rel.has_pair", card_.Drawn());
        host.publish_i64(u, "rel.pair_live", pair_ && card_.Live() && card_slot_ == *pair_);
        const auto here = Current(); // [GO]
        const auto taken = here && pair_ ? IndexOf(*here, *pair_) : SIZE_MAX;
        const bool meets = tlc::gestures::MeetOn && taken != SIZE_MAX && CanGo(*here, taken);
        host.publish_i64(u, "rel.can_meet", meets && card_.Drawn());
        host.publish_i64(u, "rel.meet_live", meets && card_.Live());
        host.publish_i64(u, "rel.pair_dy", card_on_top_ ? -tlc::PairTop : 0);
        host.publish_i64(u, "rel.pair_s", card_.Value(now, PairScale));
        PublishAlpha(host, "rel.fx", card_.Value(now, PairAlpha));
        if (card_.Drawn())
            host.publish_text(u, "rel.pair", card_key_.c_str());

        lifted_ = pair_ && (lifted_ || (card_.Live() && card_slot_ == *pair_));
        if (const int to = RestOf(web_->layout); !recentre_ && to != rise_to_) {
            rise_from_ = RiseAt(tick_at_);
            rise_to_ = to;
            rise_at_ = lifted_ ? tick_at_ : closed_at_.value_or(tick_at_);
        }
        closed_at_.reset();
        Moving(RiseAt(tick_at_) != rise_to_);
    }

    // The face that is chosen, in its orange ring: at once, with a small pop. The ring goes with the card.
    void PublishChosen(const EdenDsmodHostApi& host, const ResidentKeys& keys) {
        void* u = host.userdata;
        const auto open = pair_ && !recentre_ ? TieIndex(keys.ties, *pair_) : SIZE_MAX;
        int alpha = 255;
        if (open != SIZE_MAX) {
            const bool first = chosen_ != pair_;
            if (first)
                chosen_at_.reset();
            chosen_ = pair_;
            chosen_key_ = keys.chosen[open];
            if (!chosen_at_ && Here(chosen_key_))
                chosen_at_ = first && pair_at_ ? *pair_at_ : tick_at_;
        } else if (chosen_ && card_.Drawn() && card_slot_ == *chosen_ && !(recentre_ && !recentre_->heroes.empty())) {
            alpha = card_.Value(Us(tick_at_), tlc::motion::PairAlpha);
        } else {
            chosen_.reset();
        }
        const auto at = chosen_ ? TieIndex(web_->ties, *chosen_) : SIZE_MAX;
        host.publish_i64(u, "rel.has_sel", at != SIZE_MAX);
        if (at == SIZE_MAX)
            return;
        const int frame = chosen_at_ ? FramesSince(*chosen_at_) : 0;
        Moving(chosen_at_ && frame < tlc::motion::Last(tlc::RelationPop));
        const auto& n = web_->layout.around[at];
        host.publish_text(u, "rel.sel", chosen_key_.c_str());
        host.publish_i64(u, "rel.sel_x", std::lround(n.x) - FaceHalf);
        host.publish_i64(u, "rel.sel_y", std::lround(n.y) - FaceHalf + RiseAt(tick_at_));
        host.publish_i64(u, "rel.sel_s", tlc::motion::At(tlc::RelationPop, frame));
        PublishAlpha(host, "rel.sel_fx", alpha);
    }

    // The page of relations, around the resident asked for (the first one, until a row is chosen).
    std::size_t PublishRelations(const EdenDsmodHostApi& host, const Snapshot& snap) {
        void* u = host.userdata;
        auto centre = IndexOf(snap, focus_);
        if (centre == SIZE_MAX && !snap.residents.empty()) {
            centre = 0;
            focus_ = (*snap.island.residents)[0].slot;
            pair_.reset(); // of people who are gone: their card too, at once
            card_ = {};
            chosen_.reset();
            lifted_ = false;
        }
        if (centre >= snap.residents.size()) {
            web_.reset();
            return SIZE_MAX;
        }
        if (web_revision_ != snap.revision) { // a new save ends what was moving, at once
            web_revision_ = snap.revision;
            if (recentre_ || (web_ && web_->slot != *focus_))
                web_.reset();
        }
        if (!web_ || IndexOf(snap, web_->slot) == SIZE_MAX) {
            OpenWeb(snap.residents[centre], *focus_);
        } else if (const auto& keys = snap.residents[IndexOf(snap, web_->slot)];
                   !recentre_ && (web_->graph != keys.graph || web_->colours != keys.colours)) {
            // Changed by a save: the old picture stays until the host has the new one.
            if (!web_old_)
                web_old_ = tick_at_;
            if ((Here(keys.graph) && Here(keys.colours)) || tick_at_ - *web_old_ >= PictureWait)
                SetWeb(keys, web_->slot);
        } else {
            web_old_.reset();
        }
        if (!recentre_ && web_->slot != *focus_)
            StartRecentre(snap, centre);
        const int alpha = recentre_ ? StepRecentre(snap, centre) : 255;
        if (!recentre_ || recentre_->turned)
            focus_at_.reset();
        const std::size_t middle = IndexOf(snap, web_->slot);
        const auto& keys = snap.residents[middle];
        web_ready_ = alpha > 0 && web_->graph == keys.graph && (!recentre_ || recentre_->turned) && Here(web_->graph);
        if (late_tap_ && (web_ready_ || !recentre_) && web_->slot == *focus_) {
            const auto tap = *std::exchange(late_tap_, std::nullopt);
            RelationTap(tap);
        }
        if (pair_ && web_->slot == *focus_ && (TieIndex(web_->ties, *pair_) == SIZE_MAX || TieIndex(keys.ties, *pair_) == SIZE_MAX))
            ClosePair();
        PublishPair(host, keys);
        PublishChosen(host, keys);
        PublishHeroes(host);
        host.publish_text(u, "rel.graph", web_->graph.c_str());
        host.publish_i64(u, "rel.web_dy", RiseAt(tick_at_));
        PublishAlpha(host, "rel.web_fx", alpha);
        host.publish_i64(u, "rel.has_key", !web_->colours.empty());
        if (!web_->colours.empty())
            host.publish_text(u, "rel.key", web_->colours.c_str());
        PublishAhead(host, snap, middle);
        return centre;
    }

    static int MsSince(Clock::time_point start) {
        return int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
    }

    // Asset worker only. Words of the game, in the language of the save when the game has it.
    std::optional<tlc::Picture> Draw(const EdenDsmodHostApi& host, const tlc::GameArt& art, const Snapshot& snap,
                                     const Ask& ask) {
        const auto& island = snap.island;
        if (ask.kind == Ask::Heading)
            return art.Heading(island);
        if (ask.kind == Ask::Face) {
            const auto& seen = ask.resident < snap.portraits.size() ? snap.portraits[ask.resident] : nullptr;
            return art.FacePicture(seen ? &seen->picture : nullptr, ask.ring, ask.diameter, ask.badge, ask.cloud,
                                   ask.cloud ? &*ItemWords(host, snap.lang) : nullptr);
        }
        const auto words = ItemWords(host, snap.lang);
        if (ask.kind == Ask::Title)
            return art.IslandTitle(island, *words);
        const auto& r = (*island.residents)[ask.resident];
        const auto face = [&](std::size_t i) {
            return i < snap.portraits.size() && snap.portraits[i] ? &snap.portraits[i]->picture : nullptr;
        };
        if (ask.kind == Ask::Piece) { // B2: the name only, nothing else (the sheet stays read-only)
            const auto catalog = CatalogFor(host, snap.lang);
            const auto facts = tlc::FactsOf(r, island.today, [&](tlc::Shelf shelf, std::uint32_t hash) {
                return catalog ? catalog->Find(shelf, hash) : nullptr;
            });
            if (!facts.outfit || ask.bond >= facts.outfit->size())
                return std::nullopt;
            return art.PieceBubble((*facts.outfit)[ask.bond].name);
        }
        if (ask.kind == Ask::Mii) // [WALK]
            return art.MiiCard(r, *words, tlc::FactsOf(r, island.today, [](tlc::Shelf, std::uint32_t) -> const tlc::CatalogItem* { return nullptr; }));
        if (ask.kind == Ask::Sheet || ask.kind == Ask::Tastes || ask.kind == Ask::Visit) {
            const auto catalog = CatalogFor(host, snap.lang);
            const auto facts = tlc::FactsOf(r, island.today, [&](tlc::Shelf shelf, std::uint32_t hash) {
                return catalog ? catalog->Find(shelf, hash) : nullptr;
            });
            const tlc::IconSource icons = [&](const std::string& path, int side) { return Icon(host, path, side); };
            if (ask.kind == Ask::Visit) // [SEEN]
                return art.Sheet(r, face(ask.resident), CanFind(snap, r), *words, facts, icons,
                                 ask.bond ? tlc::GameArt::Visit::Bonds : tlc::GameArt::Visit::Home);
            return ask.kind == Ask::Sheet ? art.Sheet(r, face(ask.resident), CanFind(snap, r), *words, facts, icons)
                                          : art.Tastes(facts, icons, *words);
        }
        if (ask.kind == Ask::Bond) {
            const auto& b = (*r.bonds)[ask.bond];
            return art.BondCard(b, FindSlot(island, b.slot), face(IndexOfSlot(island, b.slot)), *words);
        }
        if (ask.kind == Ask::Graph) {
            std::vector<const tlc::Picture*> faces;
            for (std::size_t k = 0; k < island.residents->size(); ++k)
                faces.push_back(face(k));
            return art.Relations(island, ask.resident, faces, *words);
        }
        if (ask.kind == Ask::Key)
            return art.RelationKey(island, ask.resident, *words);
        if (ask.kind == Ask::Pair) {
            const auto other = IndexOfSlot(island, (*r.bonds)[ask.bond].slot);
            return art.RelationPair(r, (*island.residents)[other], face(ask.resident), face(other), *words);
        }
        return art.Row(r, face(ask.resident), ask.kind == Ask::RowSelected, *words);
    }

    static std::size_t IndexOf(const Snapshot& snap, std::optional<std::uint32_t> slot) {
        return slot && snap.island.residents ? IndexOfSlot(snap.island, *slot) : SIZE_MAX;
    }

    // The pictures of one sheet. The host drops old pictures without telling us, so their keys end
    // with an epoch: within one epoch, a picture that was delivered is still in the host's cache.
    struct View {
        std::string sheet, tastes, map;
        std::vector<std::string> cards;
        int visit = 0; // [SEEN] 1, 2: opened by the game, with more than three ties or not (the sizes of its map)
        bool operator==(const View&) const = default;
    };

    // The end of a sheet's keys (cut off by LoadImage): the epoch, then the attempts at the game's
    // tables, which change until they are read.
    std::string Tag() const {
        return "#" + std::to_string(epoch_) + "." + std::to_string(catalog_attempts_.load());
    }

    void ClearSheet() {
        selected_.reset();
        wanted_.reset();
        shown_at_.reset();
        pressed_at_.reset();
        shown_ = next_ = {};
        next_of_ = {};
        tastes_ = false;
        tastes_at_.reset();
        sheet_switch_.reset();
        piece_.reset(); // B2
        piece_card_ = {};
        sheet_veiled_ = false;
    }

    bool EdgesReady() {
        if (!opened_at_)
            opened_at_ = Clock::now();
        if (!edges_ready_) {
            edges_ready_ = Clock::now() - *opened_at_ >= PictureWait;
            std::scoped_lock lock{mutex_};
            int here = 0;
            for (int i = 0; i < tlc::WaveEdges; ++i)
                here += delivered_.contains(EdgeKey + std::to_string(i));
            edges_ready_ |= here == tlc::WaveEdges;
        }
        return edges_ready_;
    }

    bool Arrived(const View& view) const {
        const auto now = Clock::now();
        const auto button = ButtonKey + ("-1" + LangTag());
        std::scoped_lock lock{mutex_};
        const auto here = [&](const std::string& key) {
            const auto it = delivered_.find(key);
            return it != delivered_.end() && now - it->second.time >= PictureSettle;
        };
        return here(view.sheet) && here(view.tastes) &&
               (view.map.empty() || map_failed_ || here(view.map)) && // no map: no wait
               here(button) &&
               std::all_of(view.cards.begin(),
                           view.cards.begin() + std::ptrdiff_t(std::min(view.cards.size(), FirstCards)), here);
    }

    // What is on screen stays until the pictures that replace it have arrived: the map or another
    // sheet after a tap, the same sheet after a save. Returns the index of the highlighted row.
    std::size_t PublishSheet(const EdenDsmodHostApi& host, const Snapshot& snap) {
        void* u = host.userdata;
        const auto target = wanted_ ? wanted_ : selected_;
        const auto index = IndexOf(snap, target);
        if (index == SIZE_MAX)
            ClearSheet();
        if (index != SIZE_MAX) {
            // A sheet drawn without the game's tables names nothing: their arrival is a new key.
            const int models = ModelsOf(snap); // C: so does the map of models
            const bool visit = followed_ == *target; // [SEEN]
            if (const std::tuple of{snap.revision, *target, visit};
                next_of_ != of || next_catalog_ != catalog_attempts_ || next_models_ != models) {
                next_of_ = of;
                next_models_ = models;
                next_catalog_ = catalog_attempts_;
                next_since_ = Clock::now();
                const auto& keys = snap.residents[index];
                const auto epoch = Tag();
                next_ = {keys.sheet + epoch, keys.tastes + epoch, keys.map.empty() ? "" : MapKey(keys.map + epoch, models), keys.bonds};
                if (visit) { // [SEEN]
                    next_.visit = keys.bonds.size() > tlc::GameArt::CardBonds ? 1 : 2;
                    next_.sheet = keys.visit + epoch;
                    next_.map = keys.visit_map.empty() ? "" : MapKey(keys.visit_map + epoch, models);
                    next_.cards.erase(next_.cards.begin(), next_.cards.begin() + std::ptrdiff_t(std::min(next_.cards.size(), tlc::GameArt::CardBonds)));
                }
                for (auto& card : next_.cards)
                    card += epoch;
            }
            // Another resident's, once it is here: the old one goes, then it comes (ListSwitch, as a tab).
            const bool here = next_ != shown_ && (Arrived(next_) || Clock::now() - next_since_ >= PictureWait);
            bool take = here;
            const auto other = [&] { return selected_ != target || (next_.visit != 0) != (shown_.visit != 0); };
            if (sheet_veiled_ && !other())
                sheet_veiled_ = false;
            if (sheet_veiled_) {
                sheet_switch_.reset(); // nothing is seen: no way out to wait for
            } else if (take && selected_ && other() && residents_page_ && !wave_.Covers()) { // [WAVE] hidden: at once
                if (!sheet_switch_ || sheet_switch_->in_at)
                    StartSwitch(sheet_switch_, index, tlc::fx::TabOut, tlc::fx::TabIn);
                take = FramesSince(sheet_switch_->out_at) >= tlc::fx::Frames(tlc::fx::TabOut);
            }
            if (take) {
                const bool changed = other();
                shown_ = next_;
                sheet_veiled_ = false;
                if (changed) {
                    if (sheet_switch_ && selected_)
                        sheet_switch_->in_at = tick_at_;
                    else
                        shown_at_ = wave_.Covers() ? FramesAgo(tlc::fx::Frames(tlc::fx::ProfIn)) : tick_at_; // [WAVE]
                    piece_.reset(); // B2: another resident, no balloon
                    piece_card_ = {};
                }
                selected_ = target;
                wanted_.reset();
            }
            if (sheet_switch_ && !sheet_switch_->in_at && (!here || !other())) {
                int f = 0; // asked for again, or the one to come is another, not here yet: back, never darker
                while (tlc::fx::At(tlc::fx::TabIn, f) < SwitchAlpha(*sheet_switch_, tlc::fx::TabOut, tlc::fx::TabIn))
                    ++f;
                sheet_switch_->in_at = FramesAgo(f);
            }
            const auto ahead = std::min(next_.cards.size(), NextCards);
            host.publish_text(u, "next.sheet", next_.sheet.c_str());
            host.publish_text(u, "next.tastes", next_.tastes.c_str());
            if (!next_.map.empty())
                host.publish_text(u, "next.map", next_.map.c_str());
            host.publish_i64(u, "next.cards", std::int64_t(ahead));
            PublishCards(host, "c%zu.next", next_.cards, ahead);
        }
        host.publish_i64(u, "sel.open", selected_.has_value());
        PublishSheetParts(host, snap);
        return index;
    }

    // The opacities of the sheet and what they carry: the sheet, its relations or its foods, the balloon.
    void PublishSheetParts(const EdenDsmodHostApi& host, const Snapshot& snap) {
        using namespace tlc::motion;
        void* u = host.userdata;
        if (sheet_switch_ && (!residents_page_ || (sheet_switch_->in_at && FramesSince(*sheet_switch_->in_at) >=
                                                                               tlc::fx::Frames(tlc::fx::TabIn))))
            sheet_switch_.reset();
        if (tastes_at_ && FramesSince(*tastes_at_) >= Last(FoodInFoods))
            tastes_at_.reset();
        // MiiTouch_MiiProfile_00 FoodListIn and FoodListOut: one list goes, then the other comes.
        const int f = tastes_at_ ? FramesSince(*tastes_at_) : Last(FoodInFoods);
        const auto foods = std::uint8_t(At(tastes_ ? FoodInFoods : FoodOutFoods, f));
        const auto ranking = std::uint8_t(At(tastes_ ? FoodInRanking : FoodOutRanking, f));
        const int visit = selected_ ? shown_.visit : 0; // [SEEN]
        host.publish_i64(u, "sel.foods", selected_ && !visit && foods > 0);
        host.publish_i64(u, "sel.relations", selected_ && !visit && !tastes_); // who takes the finger: at once
        host.publish_i64(u, "sel.own", selected_ && !visit); // [SEEN] opened by hand: its parts are there
        host.publish_i64(u, "sel.visit", visit != 0);
        std::uint8_t sheet = 0;
        if (selected_) {
            const int in = FramesSince(*shown_at_);
            sheet = sheet_veiled_ ? std::uint8_t(0) : tlc::fx::At(tlc::fx::ProfIn, in);
            if (sheet_switch_)
                sheet = tlc::fx::Mul(sheet, SwitchAlpha(*sheet_switch_, tlc::fx::TabOut, tlc::fx::TabIn));
            Moving(in < tlc::fx::Frames(tlc::fx::ProfIn) || tastes_at_ ||
                   (sheet_switch_ && (sheet_switch_->in_at || sheet > 0)));
            host.publish_i64(u, "sel.slot", *selected_);
            host.publish_text(u, "sel.sheet", shown_.sheet.c_str());
            host.publish_text(u, "sel.tastes", shown_.tastes.c_str());
            PublishAlpha(host, "sel.fx", sheet);
            sheet_fx_ = Shown(ResidentsPage) ? tlc::fx::Mul(content_, sheet) : 0; // [SEEN]
            PublishAlpha(host, "sel.rank_fx", tlc::fx::Mul(sheet, ranking));
            PublishAlpha(host, "sel.food_fx", tlc::fx::Mul(sheet, foods));
            host.publish_i64(u, "sel.has_house", !shown_.map.empty() && !visit);
            const auto whose = visit ? SIZE_MAX : IndexOf(snap, selected_); // [GO]
            host.publish_i64(u, "sel.can_go", whose != SIZE_MAX && CanGo(snap, whose));
            host.publish_i64(u, "sel.home1", !shown_.map.empty() && visit == 1); // [SEEN]
            host.publish_i64(u, "sel.home2", !shown_.map.empty() && visit == 2); // [SEEN]
            if (!shown_.map.empty())
                host.publish_text(u, "sel.map", shown_.map.c_str());
            host.publish_i64(u, "sel.bonds", visit ? 0 : std::int64_t(shown_.cards.size()));
            host.publish_i64(u, "sel.more", visit ? std::int64_t(shown_.cards.size()) : 0); // [SEEN]
            PublishCards(host, "b%zu.card", shown_.cards, shown_.cards.size());
        }
        // B2: the balloon of the piece tapped (Balloon_Message_00 In, then Out), until the next tap or
        // the end of the sheet. Another piece: its own balloon comes in the place of the old one.
        const auto now = Us(tick_at_);
        const auto shown = IndexOf(snap, selected_);
        if (piece_ && (shown == SIZE_MAX || *piece_ >= snap.residents[shown].pieces.size()))
            piece_.reset(); // a new save without that piece
        piece_card_.Step(now, BalloonAlpha);
        if (piece_ && !pressed_at_) {
            const auto key = snap.residents[shown].pieces[*piece_] + Tag();
            host.publish_text(u, "sel.piece_next", key.c_str());
            const bool same = piece_card_.Drawn() && piece_at_ == *piece_;
            if (CardHere(key)) {
                if (!same) // from its second frame over another one: the first shows nothing
                    piece_card_ = {Card::In, now - FrameStart(piece_card_.Drawn() ? 1 : 0)};
                piece_key_ = key;
                piece_at_ = *piece_;
            }
            if (same)
                Return(piece_card_, BalloonAlpha);
        } else {
            piece_card_.Leave(now, BalloonAlpha);
        }
        host.publish_i64(u, "sel.has_piece", piece_card_.Drawn());
        host.publish_i64(u, "sel.piece_s", piece_card_.Value(now, BalloonScale));
        PublishAlpha(host, "sel.piece_fx", tlc::fx::Mul(sheet, std::uint8_t(piece_card_.Value(now, BalloonAlpha))));
        if (piece_card_.Drawn())
            host.publish_text(u, "sel.piece", piece_key_.c_str());
        Moving(piece_card_.Moving());
    }

    static void PublishCards(const EdenDsmodHostApi& host, const char* format, const std::vector<std::string>& cards,
                             std::size_t count) {
        char key[32];
        for (std::size_t i = 0; i < count; ++i) {
            std::snprintf(key, sizeof key, format, i);
            host.publish_text(host.userdata, key, cards[i].c_str());
        }
    }

    // Frames from `start` to the tick being published, or to the last one for an action: what is, or
    // was, on screen.
    int FramesSince(Clock::time_point start) const {
        return tlc::motion::FramesOf(tick_at_ - start);
    }

    // The wave of the game's menus: one number per 4 px column, read from a table made in advance.
    void PublishWave(const EdenDsmodHostApi& host, const tlc::GameArt& art) {
        static const auto names = [] {
            std::array<std::array<char, 8>, tlc::WaveColumns> out{};
            for (std::size_t i = 0; i < out.size(); ++i)
                std::snprintf(out[i].data(), out[i].size(), "w%zu", i);
            return out;
        }();
        static const auto edges = [] {
            auto out = names;
            for (auto& name : out)
                name[0] = 'e';
            return out;
        }();
        // C2: still while something moves (no redraw of the background meanwhile), then on.
        const auto now = wave_stopped_at_.value_or(tick_at_);
        const auto frame = std::size_t(tlc::motion::FrameAt(Us(now - wave_stopped_)) % tlc::WaveFrames) / tlc::WaveStep;
        const auto* row = art.WaveTable().data() + frame * tlc::WaveColumns;
        for (std::size_t i = 0; i < names.size(); ++i) {
            host.publish_i64(host.userdata, names[i].data(), row[i].y);
            host.publish_i64(host.userdata, edges[i].data(), row[i].edge);
        }
    }

    void Publish(const EdenDsmodHostApi& host, const std::shared_ptr<const Snapshot>& snap) {
        void* u = host.userdata;
        const bool unreadable = !snap && failed_.load();
        host.publish_i64(u, "tlc.ready", snap != nullptr);
        host.publish_i64(u, "tlc.unreadable", unreadable);
        host.publish_i64(u, "tlc.waiting", !snap && !unreadable);

        std::shared_ptr<const tlc::GameArt> art;
        {
            std::scoped_lock lock{mutex_};
            art = art_;
        }
        host.publish_i64(u, "ui.opened", art != nullptr);
        if (art && !EdgesReady())
            art.reset(); // a moment more: the wave has no edge yet
        // [LANG] Nor before the save has told its language: else the first words would be English, then change.
        if (art && !snap && !unreadable && Clock::now() - *opened_at_ < TellWait)
            art.reset();
        if (art && !ready_at_)
            ready_at_ = tick_at_;
        PublishSwitch(host); // C2: "nav.tab" turns the pages (page_binds of the manifest)
        PublishKits(host);
#ifdef TLC_WITNESS
        host.publish_i64(u, "witness.on", witness_.Saving());
#endif
        const bool art_failed = !opened_at_ && art_attempts_ >= ArtAttempts;
        // Asking for this picture is what opens the game's files: a new key asks again.
        if (!opened_at_ && !art_failed && Clock::now() >= ask_next_) {
            ask_next_ = Clock::now() + AskInterval;
            ++asks_;
        }
        {
            std::scoped_lock lock{mutex_};
            host.publish_i64(u, "ui.again", refused_.Step(Us(tick_at_))); // [LOGO]
        }
        host.publish_text(u, "ui.wave", (WaveKey + std::to_string(asks_)).c_str());
        host.publish_i64(u, "ui.ready", art != nullptr);
        host.publish_i64(u, "ui.failed", art_failed);
        host.publish_i64(u, "ui.loading", !art && !art_failed && snap);
        if (art) {
            wave_art_ = art; // PublishBeat
            if (!art_logged_) {
                art_logged_ = true;
                char line[64];
                std::snprintf(line, sizeof line, "TLC game art ready in %d ms", art_ms_.load());
                host.log(u, EDEN_DSMOD_LOG_INFO, line);
            }
        }
        if (!snap)
            return;

        if (snap->generation != logged_) {
            logged_ = snap->generation;
            char line[96];
            std::snprintf(line, sizeof line, "TLC save generation %u, %lld s after the previous one",
                          snap->generation, static_cast<long long>(snap->since_previous));
            host.log(u, EDEN_DSMOD_LOG_INFO, line);
        }
        if (snap->revision != logged_revision_) { // every key may change: a save or a portrait
            logged_revision_ = snap->revision;
            char line[64];
            std::snprintf(line, sizeof line, "TLC snapshot revision %u", snap->revision);
            host.log(u, EDEN_DSMOD_LOG_INFO, line);
        }
        if (const int seen = seen_count_; seen != logged_seen_) {
            logged_seen_ = seen;
            char line[96];
            std::snprintf(line, sizeof line, "TLC portraits: %d seen in the game, %d files written, %d failed",
                          seen, written_.load(), lost_.load());
            host.log(u, EDEN_DSMOD_LOG_INFO, line);
        }
        host.publish_i64(u, "tlc.generation", snap->generation);
        host.publish_text(u, "tlc.heading", snap->heading.c_str());
        host.publish_text(u, "tlc.title", snap->title.c_str());
        host.publish_text(u, "ui.ties", (std::string{TiesTitleKey} + LangTag().substr(1)).c_str());
        host.publish_text(u, "ui.button",
                          ((FromMap() ? ReturnKey : ButtonKey) + std::to_string(pressed_at_ ? std::min(FramesSince(*pressed_at_), tlc::ButtonFrames - 1) : -1) + LangTag()).c_str());
        std::size_t highlighted = SIZE_MAX;
        if (art) {
            const auto shown = PublishSheet(host, *snap);
            if (residents_page_) // with its sheet; the island's page has none
                highlighted = shown;
        }
        host.publish_i64(u, "tlc.show_map", art && !snap->terrain.empty());
        const int to_see = art && textures_.request && tlc::gestures::TourOn && snap->island.residents ? go_.ToSee(*snap, Talkers()) : 0; // [GO]
        host.publish_i64(u, "map.tour", to_see > 0);
        if (to_see > 0)
            host.publish_text(u, "map.tour_src", (TourKey + std::to_string(to_see)).c_str());
        host.publish_i64(u, "map.can_build", art && snap->has_built && build_.Possible()); // [BUILD] the way to its page
        host.publish_i64(u, "tlc.map_failed", art && !snap->terrain.empty() && map_failed_);
        if (!snap->terrain.empty()) {
            AskModels(snap);
            walk_.live.Sample(host, *snap, page_.value_or(tab_) == 0, room_, walk_.walk, started_); // [LIVE]
            walk_.Sample(Us(tick_at_) / 1000); // [WALK]
            const auto map = IslandMap(*snap);
            host.publish_text(u, "tlc.map", map.c_str());
            std::scoped_lock lock{mutex_}; // the map on screen is this save's once the host has it (MapTap)
            if (const auto it = map.starts_with(snap->terrain) ? delivered_.find(map) : delivered_.end();
                it != delivered_.end() && Clock::now() - it->second.time >= PictureSettle) {
                map_shown_ = snap->ground_of;
                walk_.walk.MapHere(WalkNumber(map)); // [WALK]
            }
        }
        PublishHome(host, *snap);
        if (art) {
            PublishWait(host, !snap->terrain.empty() && !map_failed_ && !map_shown_); // [LIGHT]
            PublishWalk(host, *snap);                                                // [WALK]
        }
        if (art)
            LogMemory(host, *snap, *art);
        if (art) // E: the card of a placed object
            PublishPlace(host, *snap);
        if (art && items_page_)
            PublishItems(host, *snap);
        else
            ShutItem(); // D2: a thing's card closes with its page
        if (art && relations_page_)
            highlighted = PublishRelations(host, *snap);
        else
            LeaveRelations();
        const auto count = art ? std::min(snap->residents.size(), MaxResidents) : 0;
        host.publish_i64(u, "tlc.residents", std::int64_t(count));
        char key[32];
        for (std::size_t i = 0; i < count; ++i) {
            const auto& keys = snap->residents[i];
            std::snprintf(key, sizeof key, "r%zu.row", i);
            host.publish_text(u, key, (i == highlighted ? keys.row_selected : keys.row).c_str());
        }
    }

    bool ReadFile(const char* path, std::vector<std::uint8_t>& out) const {
        const auto size = save_.read_save_file(save_.userdata, path, 0, nullptr, 0);
        if (size == 0 || size > MaxSaveFile)
            return false;
        out.resize(size);
        return save_.read_save_file(save_.userdata, path, 0, out.data(), size) == size;
    }

    void Run() {
#ifdef __linux__
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), 10);
#endif
        try {
            Loop();
        } catch (...) {
            failed_ = true; // out of memory: keep the last good snapshot, stop refreshing
        }
    }

    // Worker only. Gives every resident the portrait we have, from memory or from its file, and
    // makes the snapshot current.
    void Show(std::shared_ptr<Snapshot> next) {
        std::optional<LanguageBlock::Pack> pack;
        next->lang = Speak(LanguageBlock::Of(next->island), pack); // [LANG]
        next->can_see = textures_.request != nullptr;
        next->revision = ++revision_;
        faces_pending_ = false; // every face known is in it
        next->portraits.clear();
        if (next->island.residents) {
            for (const auto& r : *next->island.residents) {
                const auto key = PortraitKey(next->island, r);
                const auto [it, unknown] = portraits_.try_emplace(key);
                if (unknown) {
                    if (auto picture = tlc::LoadPortrait(folder_, key)) {
                        const auto hash = tlc::PortraitHash(*picture);
                        it->second = std::make_shared<const Portrait>(Portrait{std::move(*picture), hash});
                    }
                }
                next->portraits.push_back(it->second);
            }
        }
        NameKeys(*next);
        if (pack) { // [LANG] all at once, nothing being drawn
            std::scoped_lock drawing{draw_mutex_};
            std::scoped_lock lock{art_mutex_, catalog_mutex_, mutex_};
            language_.Set(LanguageBlock::Of(next->island), next->lang);
            art_ = std::move(pack->art);
            words_ = std::move(pack->words);
            words_language_ = next->lang;
            catalog_ = std::move(pack->catalog); // null: it was not there when the rest was read; read when asked for
            catalog_bytes_ = catalog_ ? catalog_->Bytes() : 0;
            stock_.reset();
            previous_.reset(); // what they named is in the other language
            snapshot_ = std::move(next);
            spoken_.notify_all(); // [LOGO]
            return;
        }
        std::scoped_lock lock{mutex_};
        again_ |= art_ && art_->Language() != next->lang; // the art was opened meanwhile, before it knew of this save
        previous_ = std::move(snapshot_); // its keys may still be in the host's queue (LoadImage)
        snapshot_ = std::move(next);
        spoken_.notify_all(); // [LOGO]
    }

    // [LANG] Worker only. The language of the next snapshot, for the one its save asks for. When that changes, the
    // fonts, the words and the tables are read here into `pack`, for Show() to put in place: the old snapshot stays on
    // screen meanwhile, whole. When they cannot be read, the old language stays, whole too.
    tlc::Lang Speak(tlc::Lang asked, std::optional<LanguageBlock::Pack>& pack) {
        std::shared_ptr<const tlc::GameArt> art;
        std::optional<EdenDsmodHostApi> host;
        {
            std::scoped_lock lock{mutex_};
            if (language_.Speaks(asked) || !art_ || !rom_host_ || !language_.MayTry())
                return language_.For(asked);
            art = art_;
            host = rom_host_;
        }
        bool tables = false;
        {
            std::scoped_lock lock{catalog_mutex_};
            tables = catalog_ != nullptr;
        }
        const auto start = Clock::now();
        try {
            pack = LanguageBlock::Load([&](const std::string& p) { return Stopping() ? std::nullopt : ReadGame(*host, p); }, *art, asked, tables);
        } catch (const std::exception&) {
            pack.reset();
        }
        char line[96];
        std::snprintf(line, sizeof line, "TLC language %s: %s in %d ms", CodeOf(asked),
                      pack ? CodeOf(pack->art->Language()) : "unreadable", MsSince(start));
        host->log(host->userdata, pack ? EDEN_DSMOD_LOG_INFO : EDEN_DSMOD_LOG_WARNING, line);
        if (pack)
            return pack->art->Language();
        std::scoped_lock lock{mutex_};
        return language_.For(asked);
    }

    bool Stopping() {
        std::scoped_lock lock{mutex_};
        return stop_;
    }

    // Worker only. A portrait counts once two copies in a row show it: the list slides in, the hand
    // moves, and a copy can be taken while the game is still drawing. A name is read once per place.
    void ReadList(const std::vector<std::uint8_t>& frame) {
        const auto snap = Current();
        std::shared_ptr<const tlc::GameArt> art;
        {
            std::scoped_lock lock{mutex_};
            art = art_;
        }
        std::vector<Spot> spots;
        for (auto& tile : tlc::FindPortraits(frame.data()))
            spots.push_back({std::move(tile), std::nullopt, false});
        if (!snap || !snap->island.residents || !art) {
            spots_ = std::move(spots);
            spots_of_ = 0;
            return;
        }
        std::vector<std::string> names;
        for (const auto& r : *snap->island.residents)
            names.push_back(r.name);
        for (auto& spot : spots) {
            if (Stopping())
                return;
            const auto before = std::ranges::find_if(spots_, [&](const Spot& b) {
                return b.tile.x == spot.tile.x && b.tile.y == spot.tile.y && b.tile.name.r == spot.tile.name.r &&
                       tlc::SamePortrait(b.tile.portrait, spot.tile.portrait);
            });
            if (before == spots_.end()) {
                // Not steady yet. Who has no portrait at all gets this one already: the list is often open for one copy only.
                // A better one takes its place once two agree.
                const auto who = tlc::WhichName(*art, spot.tile.name, names);
                if (who && !portraits_[PortraitKey(snap->island, (*snap->island.residents)[*who])])
                    spot.who = who;
                continue;
            }
            spot.named = true;
            spot.who = before->named && spots_of_ == snap->generation ? before->who
                                                                       : tlc::WhichName(*art, spot.tile.name, names);
        }
        spots_ = std::move(spots);
        spots_of_ = snap->generation;
        bool changed = false;
        for (const auto& spot : spots_) {
            // A resident claimed by two places, for one who is not in the save yet: neither.
            if (!spot.who || std::ranges::count(spots_, spot.who, &Spot::who) > 1)
                continue;
            const auto key = PortraitKey(snap->island, (*snap->island.residents)[*spot.who]);
            seen_.insert(key);
            auto& known = portraits_[key];
            if (known && tlc::SamePortrait(known->picture, spot.tile.portrait))
                continue;
            known = std::make_shared<const Portrait>(
                Portrait{spot.tile.portrait, tlc::PortraitHash(spot.tile.portrait)});
            ++(tlc::SavePortrait(folder_, key, spot.tile.portrait) ? written_ : lost_);
            changed = true;
        }
        seen_count_ = int(seen_.size());
        faces_pending_ |= changed;
        ShowFaces();
    }

    // Worker only. New faces wait for FacesEvery since the last ones (Loop calls this again).
    void ShowFaces() {
        if (!faces_pending_ || (faces_shown_ && Clock::now() - *faces_shown_ < FacesEvery))
            return;
        const auto snap = Current();
        if (!snap)
            return;
        faces_pending_ = false;
        faces_shown_ = Clock::now();
        auto next = std::make_shared<Snapshot>();
        next->island = snap->island;
        next->generation = snap->generation, next->ground_of = snap->ground_of;
        next->since_previous = snap->since_previous;
        next->player = snap->player;
        next->things = snap->things;
        next->has_built = snap->has_built;
        Show(std::move(next));
    }

    // Worker only: the pages with their own files read the save, and write their own.
    // Another file of the save, by its path.
    std::function<std::optional<tlc::ByteVector>(const std::string&)> SaveFile() {
        return [this](const std::string& path) -> std::optional<tlc::ByteVector> {
            tlc::ByteVector out;
            return !Stopping() && ReadFile(path.c_str(), out) ? std::optional{std::move(out)} : std::nullopt;
        };
    }
    void SaveKits(const std::shared_ptr<const Snapshot>& snap, const tlc::SaveContainer& player, const tlc::SaveContainer& mii,
                  const tlc::SaveContainer& map, bool watched) {
        const auto file = SaveFile();
        for (std::size_t i = 0; i < KitWords.size() && !Stopping(); ++i) {
            try {
                Kit(i).Save({snap->generation, snap->island, player, mii, map, file, watched});
            } catch (const std::exception&) { // that page keeps what it had
            }
        }
    }
    void WorkKit(std::size_t i) {
        const auto folder = folder_.empty() ? folder_ : folder_.parent_path();
        std::error_code error;
        if (!folder.empty())
            std::filesystem::create_directories(folder, error);
        try {
            Kit(i).Work(error ? std::filesystem::path{} : folder);
        } catch (const std::exception&) {
        }
    }

    // Residents who left, other islands: the oldest are forgotten once there are far more files
    // than residents. Never those of the island being played.
    void ForgetOldPortraits() {
        std::error_code error;
        std::vector<std::filesystem::path> files;
        for (std::filesystem::directory_iterator it{folder_, error}, end; !error && it != end; it.increment(error)) {
            const auto key = std::strtoull(it->path().stem().string().c_str(), nullptr, 16);
            if (it->path().extension() == ".portrait" && !portraits_.contains(key))
                files.push_back(it->path());
        }
        if (files.size() + portraits_.size() <= MaxPortraitFiles)
            return;
        std::ranges::sort(files, {}, [](const auto& f) {
            std::error_code ignored;
            return std::filesystem::last_write_time(f, ignored);
        });
        for (std::size_t i = 0; i + MaxPortraitFiles < files.size() + portraits_.size() && i < files.size(); ++i)
            std::filesystem::remove(files[i], error);
    }

    // [LIVE] Worker only: the snapshot on screen, with what the game says since its save. The journal and the pages with
    // their own files stay on the save (SaveKits).
    void FollowGame() {
        if (data_.WantsNames())
            if (std::unique_lock lock{catalog_mutex_, std::try_to_lock}; lock && catalog_)
                data_.Names(*catalog_);
        const auto troubles = seen_residents_.Troubles();
        const auto snap = Current();
        const bool changed = snap && data_.Read(troubles.get());
        mii_.Live(data_.Editor());
        const bool moved = changed && snap->player && *snap->player != data_.Followed().Player();
        owned_due_ |= moved;
        if (snap && kits_of_ == snap->generation) { // those pages have this save
            const bool due = std::exchange(owned_due_, false);
            if (const auto now = data_.OwnedMoved(due)) {
                const auto player = due ? tlc::SaveContainer::Parse(data_.Followed().Player()) : std::nullopt;
                for (std::size_t i = 0; i < KitWords.size(); ++i)
                    Kit(i).Owned(player ? &*player : nullptr, *now);
            }
        }
        const auto* ground = snap ? data_.GroundMoved() : nullptr;
        if (!changed && !ground)
            return;
        auto next = std::make_shared<Snapshot>();
        next->island = snap->island;
        next->generation = snap->generation, next->ground_of = snap->ground_of;
        if (ground) { // as a new save, for what is drawn from it; the journal and the pages with their own files wait for the real one
            const auto player = snap->player ? tlc::SaveContainer::Parse(*snap->player) : std::nullopt;
            const auto mii = tlc::SaveContainer::Parse(ground->mii), map = tlc::SaveContainer::Parse(ground->map);
            if (player && mii && map) {
                next->island = tlc::DecodeIsland(&*player, &*mii, &*map);
                if (auto made = tlc::ReadCreations(*player, SaveFile()))
                    tlc::PlaceCreations(next->island, std::move(*made), *mii, *map);
                next->ground_of = ++grounds_;
            }
        }
        data_.Followed().Apply(next->island);
        next->since_previous = snap->since_previous;
        next->player = snap->player;
        next->things = snap->things;
        if (moved) {
            next->player = std::make_shared<const std::vector<std::uint8_t>>(data_.Followed().Player());
            ++next->things;
        }
        next->has_built = snap->has_built;
        Show(std::move(next));
    }

    void Loop() {
        Clock::time_point game_next{}; // [LIVE]
        SaveFiles shown, previous;
        std::uint32_t generation = 0;
        Clock::time_point changed{};
        Clock::time_point read_next{};
        bool list = false, watched = false; // the save shown was still the file's at the last look, just before
        std::optional<std::chrono::system_clock::time_point> looked; // the calendar goes on while the console sleeps
        std::array<bool, KitWords.size()> kits{};
        folder_ = PortraitFolder();
        for (;;) {
            {
                std::unique_lock lock{mutex_};
                const auto work = [this] { return std::ranges::find(kit_work_, true) != kit_work_.end(); };
                wake_.wait_until(lock, generation ? std::min(read_next, game_next) : read_next, [&] { return stop_ || list_ready_ || again_ || work(); });
                if (stop_)
                    return;
                list = list_ready_;
                kits = std::exchange(kit_work_, {});
                if (std::exchange(again_, false)) { // [LANG]
                    faces_pending_ = true;
                    faces_shown_.reset();
                }
            }
            for (std::size_t i = 0; i < kits.size(); ++i)
                if (kits[i])
                    WorkKit(i);
            if (list) {
                ReadList(list_frame_);
                std::scoped_lock lock{mutex_};
                list_ready_ = false;
            } else {
                ShowFaces();
            }
            if (generation && Clock::now() >= game_next) { // [LIVE]
                game_next = Clock::now() + DataBlock::Every;
                try {
                    FollowGame();
                } catch (const std::exception&) { // out of memory: what is shown stays
                }
            }
            if (Clock::now() < read_next)
                continue;
            SaveFiles now;
            const bool read = ReadFile("Player.sav", now.player) && ReadFile("Mii.sav", now.mii) &&
                              ReadFile("Map.sav", now.map);
            bool settled = !read || (generation != 0 && now == shown);
            const auto day = std::chrono::system_clock::now();
            const bool close = looked && day >= *looked && day - *looked < WatchGap;
            looked = day;
            watched = read && generation != 0 && (now == shown || (watched && close));
            if (!read) {
                failed_ = true;
            } else if (!settled && now == previous) {
                // Two identical reads in a row: the game is not in the middle of writing.
                settled = true;
                const auto player = tlc::SaveContainer::Parse(now.player);
                const auto mii = tlc::SaveContainer::Parse(now.mii);
                const auto map = tlc::SaveContainer::Parse(now.map);
                if (player && mii && map) {
                    const auto at = Clock::now();
                    const std::int64_t elapsed =
                        generation == 0
                            ? -1
                            : std::chrono::duration_cast<std::chrono::seconds>(at - changed).count();
                    changed = at;
                    auto next = std::make_shared<Snapshot>();
                    next->island = tlc::DecodeIsland(&*player, &*mii, &*map);
                    // [STUDIO] the player's creations: read with the save, named on the map
                    if (auto made = tlc::ReadCreations(*player, SaveFile()))
                        tlc::PlaceCreations(next->island, std::move(*made), *mii, *map);
                    next->player = std::make_shared<const std::vector<std::uint8_t>>(now.player);
                    next->generation = ++generation, next->ground_of = ++grounds_;
                    next->since_previous = elapsed;
                    next->has_built = player->UInt64("Player.LastIslandEditTime").value_or(0) != 0; // 0 or unreadable: no button
                    Show(std::move(next));
                    const auto saved = Current();
                    data_.Save(saved->island, now.player, *mii, now.mii, now.map); // [LIVE] then at once what the game says since
                    try {
                        FollowGame();
                    } catch (const std::exception&) {
                    }
                    game_next = Clock::now() + DataBlock::Every;
                    SaveKits(saved, *player, *mii, *map, watched);
                    kits_of_ = saved->generation, owned_due_ = saved->player && *saved->player != data_.Followed().Player();
                    shown = now;
                    // Only once the island is known, so that its own portraits are spared.
                    if (const auto snap = Current(); !forgot_ && snap->island.name && snap->island.residents) {
                        forgot_ = true;
                        ForgetOldPortraits();
                    }
                } else {
                    failed_ = true; // the last good snapshot, if any, stays on screen
                }
            }
            previous = std::move(now);
            read_next = Clock::now() + (settled ? Clock::duration{PollInterval} : Clock::duration{ConfirmInterval});
        }
    }

    EdenDsmodHostSaveApi save_{};
    EdenDsmodHostTextureApi textures_{};
    std::uint32_t ticks_ = 0;
    std::uint32_t logged_ = 0;
    std::uint32_t logged_revision_ = 0; // tick thread
    const Clock::time_point started_ = Clock::now();
    // Tick thread only, like Select() and Close().
    std::optional<std::uint32_t> selected_, wanted_; // the sheet on screen; the one being prepared
    std::optional<Clock::time_point> shown_at_, pressed_at_;
    View shown_, next_;
    std::tuple<std::uint32_t, std::uint32_t, bool> next_of_{}; // snapshot revision, slot, and whether the game opened it, `next_` was made for
    Clock::time_point next_since_{};
    int next_catalog_ = -1; // catalog_attempts_ when `next_` was made
    int next_models_ = 0;   // C: and ModelsOf
    std::uint64_t epoch_ = 0;
    Clock::time_point ask_next_{};
    int asks_ = 0;
    std::optional<Clock::time_point> opened_at_;
    // C2: the content's switches (PublishSwitch). Tick thread, like the actions.
    std::optional<Switch> tab_switch_, shelf_switch_;
    // [WAVE] The wave between two pages (FollowWave). Tick thread, but for what is said.
    tlc::wave::PageWave wave_;
    tlc::wave::Style wave_style_ = tlc::wave::Style::Menu;
    bool wave_full_ = false;                       // over the bar too, not only the content between two tabs
    bool wave_covered_ = false;                    // at the last tick
    bool wave_ready_ = false, wave_ahead_ = false, tab_ready_for_wave_ = false;
    bool wave_refused_ = false;                    // a finger held the page the game asked for
    std::optional<std::size_t> wave_page_;
    int wave_turned_ = 0, wave_quiet_ = 0;         // ticks since the page turned; since a picture was drawn
    int wave_print_ = 0;
    std::optional<Clock::time_point> wave_open_at_; // nothing is waited for but the pictures since then
    std::optional<tlc::Screen> wave_shop_;         // opened from the map
    std::atomic<int> images_now_{0};               // pictures being drawn (asset worker)
    std::atomic<bool> images_busy_{false};         // one has been drawn since the last tick
    tlc::wave::Art wave_masks_;                    // asset worker, draw_mutex_
    std::shared_ptr<const tlc::wave::Places> wave_places_; // mutex_
    std::size_t tab_ = tlc::nav::Logo;             // "nav.tab": the page asked for, the first one at start
    std::optional<std::size_t> page_;              // the page shown ("__page"), if the host says
    std::optional<Clock::time_point> kit_since_;   // AwaitKit: when that page was turned to
    std::size_t kit_page_ = 0;
    bool kit_in_ = false;                          // it has its pictures, or waited long enough
    std::optional<std::size_t> kit_next_;          // KitsAhead: the page we are going to
    Clock::time_point kit_next_since_{};
    bool kit_art_ = false;                         // the game's art was there at the last tick of AwaitKit
    std::uint8_t content_ = 255;                   // the content's opacity now ("ui.fx")
    std::optional<TabPress> tab_press_;            // the tab that was asked for, while it is pressed
    std::optional<ButtonPress> press_;             // the last of the other buttons, while it is pressed
    std::optional<Clock::time_point> ready_at_;    // the first tick with something to draw ("ui.ready")
    Clock::time_point tick_at_ = started_;         // the tick being published, or the last one
    bool moving_ = false;                          // something moves at this tick (Moving)
    bool beat_ = false;                            // "ui.beat"
    std::optional<Clock::time_point> beat_at_;     // its last change, while something moves
    std::shared_ptr<const tlc::GameArt> wave_art_; // whose wave PublishBeat publishes
    std::optional<Clock::time_point> wave_stopped_at_; // the wave stands still since then
    Clock::duration wave_stopped_{};               // and has stood still that long before
    bool tastes_ = false;                         // the sheet shows foods in the place of relations
    std::optional<std::size_t> piece_;            // B2: the piece of the outfit whose name is shown
    bool residents_page_ = false;                 // the page of the residents is shown
    bool items_page_ = false;                     // the page of things is shown
    bool relations_page_ = false;                 // the page of relations is shown
    std::optional<std::uint32_t> focus_, pair_;   // its middle and the other one of the open pair (slots), as asked
    std::optional<std::uint32_t> map_shown_;      // Snapshot::ground_of of the island's map on screen
    std::size_t shelf_ = 0;                    // its category
    // D2: its order, how many things it shows, and the card of one of them (its place in that order).
    tlc::ItemsSort items_sort_ = tlc::ItemsSort::Save;
    std::size_t items_count_ = 0;
    std::optional<std::size_t> item_card_;
    std::size_t item_card_shelf_ = 0;
    std::string item_card_key_;                     // its thing's key, to find it in a new stock
    std::shared_ptr<const Stock> item_card_stock_;  // the stock it was found in: the list on screen
    bool on_residents_ = false;                   // and has had a sheet since it was
    bool edges_ready_ = false;
    bool art_logged_ = false;

    // [B] state of the page of relations, tick thread
    std::optional<Web> web_;           // what is published: it follows focus_ through recentre_
    std::uint32_t web_revision_ = 0;   // of the snapshot it was last published from
    std::optional<Clock::time_point> web_old_; // its picture is of the previous snapshot since then
    bool web_ready_ = false;           // it is on screen and takes the taps
    std::optional<Recentre> recentre_;
    std::optional<Clock::time_point> focus_at_, pair_at_, closed_at_; // when the tap asked for it
    std::optional<std::int64_t> late_tap_; // made while the web changed (RelationTap)
    tlc::motion::Card card_;           // the card of the pair, with what it shows
    std::uint32_t card_slot_ = 0;
    std::string card_key_, pair_tag_;  // EpochTag of the cards around this web
    bool card_on_top_ = false, lifted_ = false; // the web is over the card
    int rise_from_ = 0, rise_to_ = 0;  // of the web, px
    Clock::time_point rise_at_{};
    std::optional<std::uint32_t> chosen_; // the face with the orange ring
    std::string chosen_key_;
    std::optional<Clock::time_point> chosen_at_;

    // [D] state of the cards and the lists, tick thread
    tlc::ItemsSort items_sort_next_ = tlc::ItemsSort::Save; // the order asked for: items_sort_ once the list is empty
    tlc::ItemsSort item_card_sort_ = tlc::ItemsSort::Save;  // the order `item_card_` is a place in
    std::optional<TabPress> shelf_press_; // the category asked for, while its icon is pressed
    std::size_t shelf_lit_ = 0;           // the one lit
    // The thing's card on screen: its veil, the card, the thing in it (a tile's key).
    tlc::motion::Card item_veil_, item_box_;
    std::string item_shown_;
    std::string item_tag_, item_shown_tag_; // EpochTag of the thing asked for and of the one on screen
    static constexpr int SlideWidth = 66; // ours: the game's 100 px, for our window (340) and its own (514)
    struct Slide {
        int way; // 1: to the next one, towards the left; -1, its mirror (supposed: the game has one file)
        Clock::time_point out_at;
        std::optional<Clock::time_point> in_at;
    };
    std::optional<Slide> item_slide_;
    int item_way_ = 1; // of the last step
    struct Arrow {
        bool on = false;
        std::optional<Clock::time_point> off_at; // the end of the list was reached
    };
    std::array<Arrow, 2> item_arrows_;                // left, right
    std::optional<Switch> sheet_switch_;              // from a resident's sheet to another's
    std::optional<Clock::time_point> tastes_at_;      // the relations and the foods are changing places
    tlc::motion::Card piece_card_;                    // the balloon on screen, of the piece `piece_at_`
    std::string piece_key_;
    std::size_t piece_at_ = 0;

    // [F] state of the integration, tick thread
    static constexpr double LocateZoom = 3;                    // ours: the widget's max_zoom (manifest.json, terrain)
    static constexpr auto MemoryEvery = std::chrono::minutes(1); // ours
    std::optional<std::array<double, 3>> home_, home_next_; // as Snapshot::map_home: what was looked for, or is
    std::optional<std::string> home_island_;                // the island they are of
    std::int64_t home_resets_ = 0;                          // "map.reset"
    std::unordered_map<std::uint32_t, std::size_t> located_; // by actor: how many times it was shown
    Clock::time_point memory_next_{};

    std::uint64_t ticket_ = 0; // the copy being made
    std::vector<std::uint8_t> frame_;
    std::int32_t look_status_ = EDEN_DSMOD_TEXTURE_PENDING;
    tlc::nav::Doorway door_;  // [DOOR] tick thread
    bool door_wave_ = false;  // [DOOR] the wave on screen is shut for what the game enters or leaves
    std::optional<Clock::time_point> look_at_, look_tick_; // the last request; the last tick that could make one
    int look_failures_ = 0;  // in a row
    bool look_list_ = false; // the list of residents was open
    std::uint64_t look_count_ = 0;

    // 0.8.0, tick thread: what the game does, and the page that follows it.
    tlc::nav::ContextNav nav_;
    std::optional<tlc::nav::Claim> claim_; // of the last picture
    tlc::GameContext context_;
    bool room_ = false;   // [LIVE] the last picture of the scene was the inside of a house; kept through a pause, until a picture says otherwise
    bool unsure_ = false; // hidden since: the context of nav_ waits for a picture that shows it again
    std::int64_t seen_since_ = 0; // of context_.seen
    bool logo_done_ = false, game_drawn_ = false;
    // The pages with their own files.
    tlc::BuildPage build_;   // [BUILD]
    tlc::ShopPage shop_;     // [SHOP]
    tlc::StudioPage studio_; // [STUDIO]
    tlc::NewsPage news_;     // [NEWS]
    tlc::JournalPage journal_; // [JOURNAL]
    tlc::DrawPage draw_;     // [DESSIN]
    tlc::MiiPage mii_;       // [MII]
    tlc::LogoPage logo_;     // [LOGO]
    std::array<bool, KitWords.size()> kit_work_{true, true, true, true, true, true, true, true}; // Work() is wanted; under mutex_
    // 0.9.0: one block per package. Their threads: at their class.
    LanguageBlock language_; // [LANG]
    SoundBlock sound_;       // [SOUND]
    SeenBlock seen_residents_; // [SEEN]
    DataBlock data_;           // [LIVE]
    GoBlock go_; // [GO]
    bool was_going_ = false; // when the finger came
    std::optional<std::uint32_t> followed_, before_; // [SEEN] the slot the game shows, and whose sheet was there
    bool sheet_veiled_ = false;                      // [SEEN] the sheet there is another's, on a page turned for followed_
    int sheet_fx_ = 0;         // [SEEN] the opacity of the sheet at this tick
    LightBlock light_;       // [LIGHT]
    WalkBlock walk_;         // [WALK]
    bool map_resident_ = false; // the last MapTap opened a resident's sheet
    std::optional<tlc::Outcome> outcome_; // [SOUND] of the action being done, when it is not plainly done or refused
    // [LIGHT] tick thread, but for the icon
    static constexpr int LoadingAfter = 12; // ours: a wait shorter than that needs no icon
    std::optional<std::int64_t> wait_since_;
    tlc::motion::Card loading_;
    tlc::loading::Icon loading_icon_; // asset worker
    // [WALK] tick thread
    static constexpr std::size_t WalkAhead = tlc::living::Walk::MostAhead;
    static constexpr int CrowdedTicks = 60; // ours
    static constexpr auto CastWait = std::chrono::seconds(3); // ours
    std::optional<Clock::time_point> cast_since_, walk_since_; // since: the island's page is there
    std::vector<std::string> walk_ahead_;
    std::array<bool, 6> bubble_kinds_{};     // SeenBlock::Kinds, and
    std::vector<std::string> bubble_keys_;   // all their drawings on the map
    std::array<bool, 4> signs_asked_{};      // by HeadSign: with them
    std::vector<tlc::living::Shown> walk_shown_;
    static_assert(tlc::living::BubbleSide == tlc::thoughts::SheetSide); // the pictures SeenBlock asks for ahead
    std::array<bool, std::size_t(tlc::thoughts::Kind::Fight) + 1> bubble_here_{};
    std::vector<std::optional<tlc::MarkerSpot>> homes_; // Homes
    std::optional<std::tuple<std::uint32_t, const void*, std::uint32_t>> homes_of_;
    std::vector<std::pair<float, float>> bubble_homes_;
    std::optional<tlc::living::Window> window_; // what the map shows at this tick
    bool walk_here_ = false;
    bool visit_home_ = false; // the one visited is at home
    tlc::living::Visit visit_;
    static constexpr double FollowBeyond = 70; // [LIVE] pixels of the screen, ours: about 3 s of their walk
    std::pair<float, float> visit_at_{};       // where the map last went after them
    std::optional<std::uint32_t> from_map_; // the resident whose whole sheet was opened from the small card
    tlc::motion::Card mii_card_;
    std::uint32_t mii_slot_ = 0;
    std::string mii_shown_, mii_tag_;
    bool mii_right_ = false;
#ifdef TLC_WITNESS
    tlc::Witness witness_{PortraitFolder().empty() ? std::filesystem::path{} : PortraitFolder().parent_path() / "temoin"};
#endif
    int logged_seen_ = 0;

    // Worker only.
    std::filesystem::path folder_;
    std::unordered_map<std::uint64_t, std::shared_ptr<const Portrait>> portraits_; // by PortraitKey
    std::unordered_set<std::uint64_t> seen_; // in the game, since it started
    struct Spot {
        tlc::Tile tile;
        std::optional<std::size_t> who; // index of the resident, when `named`
        bool named = false;
    };
    std::vector<Spot> spots_;    // of the last copy of the list
    std::uint32_t grounds_ = 0; // worker: Snapshot::ground_of
    std::uint32_t kits_of_ = 0; // worker: the save the pages with their own files have
    bool owned_due_ = false;    // worker: they do not know yet what is owned now
    std::uint32_t spots_of_ = 0; // save generation their names were read for
    bool forgot_ = false;
    bool faces_pending_ = false;                   // portraits found, not in the snapshot yet
    std::optional<Clock::time_point> faces_shown_; // the last snapshot made for portraits
    std::uint32_t revision_ = 0;
    std::atomic<int> seen_count_{0}, written_{0}, lost_{0};

    std::array<double, 3> map_view_{std::nan(""), std::nan(""), std::nan("")}; // tick thread: zoom, pan x, pan y
    // E, tick thread: the card of a placed object on the island's page (PlaceKey + actor): the one
    // asked for, the one drawn, and the save they belong to.
    std::optional<std::string> place_;
    std::string place_shown_;
    tlc::motion::Card place_card_;
    std::uint32_t place_of_ = 0;

    std::mutex map_mutex_, catalog_mutex_, icon_mutex_; // asset worker; never taken by Sample()
    std::shared_ptr<const tlc::Catalog> catalog_;
    std::shared_ptr<const tlc::MapArt> map_;
    std::atomic<int> catalog_attempts_{0};
    Clock::time_point catalog_next_{};
    struct CachedIcon {
        std::shared_ptr<const tlc::Picture> picture; // null: none
        std::list<std::string>::iterator at;         // in icon_order_
    };
    std::unordered_map<std::string, CachedIcon> icons_; // "<path>@<side>", under icon_mutex_
    std::list<std::string> icon_order_;                 // most recently used first
    std::atomic<std::size_t> icon_bytes_{0}, catalog_bytes_{0}, map_bytes_{0}; // read by LogMemory
    std::atomic<bool> map_failed_{false};
    int map_attempts_ = 0;        // failures of MapArt::Load in a row; under map_mutex_
    Clock::time_point map_next_{}; // the next one not before
    // C: the map from the game's models. Under mutex_, but for the atomic and what is said otherwise.
    static constexpr const char* ModelsTag = "#m"; // end of a key, then models_number_
    std::optional<EdenDsmodHostApi> map_host_;     // the asset worker's host, once it has had a map
    std::optional<std::uint64_t> map_wanted_;      // the last job asked for: ground, people, light
    std::optional<std::pair<std::uint64_t, int>> map_doing_; // ground and light of the one being done
    int models_light_ = 0;                         // [LIGHT] of models_
    std::optional<EdenDsmodHostApi> files_host_;   // [SOUND] the asset worker's host, once the game's files are open
    bool sounds_asked_ = false;                    // [SOUND]
    std::shared_ptr<const Snapshot> map_job_;      // the one waiting, the last wins
    std::atomic<bool> map_stop_{false};            // leaves the render being made
    std::shared_ptr<const tlc::MapGround> models_; // the last render; null: its ground cannot be drawn
    std::optional<std::uint64_t> models_of_;       // Snapshot::ground it was made for
    int models_number_ = 0;
    int models_attempts_ = 0;                      // failures in a row for that ground
    Clock::time_point models_next_{};              // no other job before
    std::string models_key_; // tick thread: the last map of models published, and its island
    std::optional<std::string> models_island_;
    std::condition_variable map_wake_;
    std::thread map_worker_;

    std::mutex stock_mutex_; // asset worker: what the player has is read once per save
    std::shared_ptr<const Stock> stock_; // read and replaced under mutex_

    std::mutex draw_mutex_; // [LANG] held while a picture is drawn, and while the language changes; taken first
    std::mutex art_mutex_; // held while the game's files are read; never taken by Sample()
    std::atomic<int> art_attempts_{0}, art_ms_{0};
    Clock::time_point art_next_{};
    std::shared_ptr<const tlc::Messages> words_;
    tlc::Lang words_language_ = tlc::DefaultLang;

    std::atomic<bool> failed_{false};
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    tlc::AskAgain refused_;   // [LOGO]
    std::condition_variable spoken_; // [LOGO] a snapshot was put in place
    bool again_ = false;      // [LANG] the snapshot once more, for the language that could be opened
    std::optional<EdenDsmodHostApi> rom_host_; // [LANG] the asset worker's host, once it has asked for a picture
    bool list_ready_ = false; // `list_frame_` waits for the worker
    std::vector<std::uint8_t> list_frame_;
    std::shared_ptr<const Snapshot> snapshot_;
    std::shared_ptr<const Snapshot> previous_; // the one before snapshot_: its pictures may still be asked for
    std::shared_ptr<const tlc::GameArt> art_;
    // Pictures the host has received: when, and how much had been sent before. Under mutex_.
    struct Delivery {
        Clock::time_point time;
        std::uint64_t bytes = 0;
    };
    std::unordered_map<std::string, Delivery> delivered_;
    std::shared_ptr<const tlc::Picture> bare_; // BareIsland's quick map; asset worker only
    std::uint32_t bare_of_ = 0;                // the save it shows
    std::uint64_t forgot_at_ = 0; // sent_bytes_ when delivered_ was last cut down
    std::uint64_t sent_bytes_ = 0;
    std::thread worker_;
};

// ---- C ABI: nothing may throw across it ---------------------------------------------------------

template <class F>
auto Guard(F&& f) noexcept -> decltype(f()) {
    try {
        return f();
    } catch (...) {
        return decltype(f())();
    }
}

EdenDsmodBool SupportsBuild(const char* build_id) {
    if (!build_id)
        return EDEN_DSMOD_FALSE;
    for (const char* build : Builds) {
        if (std::strncmp(build_id, build, std::strlen(build)) == 0)
            return EDEN_DSMOD_TRUE;
    }
    return EDEN_DSMOD_FALSE;
}

void* Create(const EdenDsmodHostApi* host, const char*) {
    return Guard([&]() -> void* {
        if (!dsmod_sdk::HostAbiMatches(host) || host->title_id != TitleId || !host->publish_i64 ||
            !host->publish_text || !host->log) {
            return nullptr;
        }
        return new Companion;
    });
}
void Destroy(void* p) {
    delete static_cast<Companion*>(p);
}
void Sample(void* p, const EdenDsmodHostApi* host) {
    Guard([&] { static_cast<Companion*>(p)->Sample(*host); });
}
void Tick(void*, const EdenDsmodHostApi*) {}

void ConfigureBase(void*, const EdenDsmodHostExtensions* host) {
    // decode_astc is the last field: an older, shorter struct does not have it.
    if (!host || host->struct_size < offsetof(EdenDsmodHostExtensions, decode_astc) + sizeof(EdenDsmodAstcDecoder))
        return;
    std::scoped_lock lock{astc_mutex};
    astc_decoder = {host->decode_astc, host->userdata};
}
EdenDsmodBool OnAction(void* p, const char* action, std::int64_t argument) {
    return Guard([&] {
        auto& companion = *static_cast<Companion*>(p);
        const std::string_view name = action ? action : "";
        companion.Touch(name, argument);
        const bool done = name == "resident_open"    ? companion.OpenSheet(argument)
               : name == "resident_goto"  ? companion.Goto(argument)
               : name == "resident_close" ? companion.Close()
               : name == "map_tap"        ? companion.MapTap(argument)
               : name == "place_close"    ? companion.PlaceClose() // E
               : name == "mii_sheet"      ? companion.MiiSheet()   // [WALK]
               : name == "mii_go"         ? companion.MiiGo()      // [GO]
               : name == "tour_next"      ? companion.TourNext()
               : name == "pair_meet"      ? companion.PairMeet()
               : name == "sheet_give"     ? companion.SheetGive(argument)
               : name == "mii_card"       ? false                  // [WALK] the small card keeps the finger from the map
               : name == "sheet_switch"   ? companion.SwitchTastes()
               : name == "sheet_piece"    ? companion.PieceTap(argument) // B2: a name, nothing else
               : name == "items_shelf"    ? companion.ChooseShelf(argument)
               : name == "tab"            ? companion.Tab(argument) // C2
               : name == "item_open"      ? companion.ItemOpen(argument) // D2
               : name == "item_close"     ? companion.ItemClose()        // D2
               : name == "item_step"      ? companion.ItemStep(argument) // D2
               : name == "items_sort"     ? companion.ItemsSort()        // D2
               // [D] actions of the cards and the lists

               // [F] actions of the integration
               : name == "locate_home"    ? companion.LocateHome()
               : name == "locate_item"    ? companion.LocateItem()

               // [B] actions of the page of relations
               : name == "rel_focus"      ? companion.Focus(argument)
               : name == "rel_tap"        ? companion.RelationTap(argument)
               : name == "rel_pair"       ? companion.PairTap(argument)

               // 0.8.0: the pages without a tab, opened by hand, and back
               : name == "page_home"      ? companion.Home()
               : name == "open_build"     ? companion.OpenBuild()
               : name == "place_shop"     ? companion.OpenShop()
               // [BUILD] [SHOP] [STUDIO] [LOGO] their own actions
                                          : companion.KitAction(name, argument);
        if (done)
            companion.Pressed(name, argument);
        companion.Acted(name, argument, done);
        return companion.Felt(name, done);
    });
}
EdenDsmodBool LoadImage(void* p, const EdenDsmodHostApi* host, const char* key, void* receiver,
                        EdenDsmodImageSink sink) {
    return Guard([&] { return static_cast<Companion*>(p)->LoadImage(*host, key, receiver, sink); });
}
void ConfigureSave(void* p, const EdenDsmodHostSaveApi* api) {
    if (p && api)
        static_cast<Companion*>(p)->Configure(*api);
}

void ConfigureTextures(void* p, const EdenDsmodHostTextureApi* api) {
    if (p && api)
        static_cast<Companion*>(p)->Configure(*api);
}

const EdenDsmodModuleApi ModuleApi{EDEN_DSMOD_MODULE_ABI_VERSION,
                                   sizeof(EdenDsmodModuleApi),
                                   0,
                                   EDEN_DSMOD_MODULE_ABI_HASH,
                                   TitleId,
                                   "Tomodachi Life Companion",
                                   EDEN_DSMOD_CAP_EXTENSIONS | EDEN_DSMOD_CAP_NO_TICK_WHEN_HIDDEN,
                                   &SupportsBuild,
                                   &Create,
                                   &Destroy,
                                   &Sample,
                                   &Tick};
const EdenDsmodModuleExtensions Extensions{EDEN_DSMOD_EXT_VERSION,
                                           sizeof(EdenDsmodModuleExtensions),
                                           EDEN_DSMOD_EXT_HASH,
                                           &ConfigureBase,
                                           &OnAction,
                                           &LoadImage};
const EdenDsmodModuleSaveExtensions SaveExtensions{EDEN_DSMOD_SAVE_EXT_VERSION,
                                                   sizeof(EdenDsmodModuleSaveExtensions),
                                                   EDEN_DSMOD_SAVE_EXT_HASH, &ConfigureSave};
const EdenDsmodModuleTextureExtensions TextureExtensions{EDEN_DSMOD_TEXTURE_EXT_VERSION,
                                                         sizeof(EdenDsmodModuleTextureExtensions),
                                                         EDEN_DSMOD_TEXTURE_EXT_HASH, &ConfigureTextures};

} // namespace

DSMOD_SDK_EXPORT_MODULE(ModuleApi)
DSMOD_SDK_EXPORT_EXTENSIONS(Extensions)
DSMOD_SDK_DEFINE_GETTER(eden_dsmod_get_save_extensions, EdenDsmodModuleSaveExtensions,
                        EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH, SaveExtensions)
DSMOD_SDK_DEFINE_GETTER(eden_dsmod_get_texture_extensions, EdenDsmodModuleTextureExtensions,
                        EDEN_DSMOD_TEXTURE_EXT_VERSION, EDEN_DSMOD_TEXTURE_EXT_HASH, TextureExtensions)
