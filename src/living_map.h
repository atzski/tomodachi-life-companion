// SPDX-License-Identifier: GPL-3.0-or-later
// The island's map as it lives: who walks on it and with which pictures (Cast, made by a worker), and the
// visit the player pays to one of them (Visit: the map glides there, a card opens beside, the map goes back
// where it was). The walk is in walkers.h, the pictures in figures.h; the widgets and the threads are
// module.cpp's ([WALK]). No dependency on Eden.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "daylight.h"
#include "figures.h"
#include "island_map.h"
#include "live_places.h" // [LIVE]
#include "map_scene.h"
#include "motion.h"
#include "walkers.h"

namespace tlc::living {

// ---- What may be changed in one place ----------------------------------------------------------------

// What a touch on a resident opens. Card: a small card beside them, over the map, and its button leads to the
// whole sheet. Sheet: the page of the residents, at once.
enum class Opens : std::uint8_t { Card, Sheet };
inline constexpr Opens OnTouch = Opens::Card;
// The map glides to who was touched, a home (map.reset) at each frame; false: it jumps there.
inline constexpr bool GlideThere = true;

// ---- Sizes, on the widget of the map (manifest.json, "terrain": 1200 x 800, 120 x 80 cells) ----------

inline constexpr double Width = 1200, Height = 800, CellPx = Width / MapWidth; // at zoom 1
constexpr double Down(double y) { return MapV(y) * Height; } // a row of cells, seen from its angle (MapSquash)
inline constexpr double RowPx = CellPx * MapSquash;
inline constexpr int FigurePx = 64;              // ours: from the feet to the top of the head, on the picture of the map
inline constexpr float FigureCells = 3.2f;       // the same in cells of the picture, 20 px each
inline constexpr int FigureWidth = 46, FigureHeight = 73, FigureFoot = 66; // FigureSheet at FigurePx: the widget "walker"
// The thought bubbles (thoughts.h) on the map, over the homes: who has one is at home.
inline constexpr int BubbleSide = 74;            // the widget "bubble{i}" and its picture, the one of the sheet
inline constexpr std::size_t MaxBubbles = 2 * MaxWalkers; // ours

// The light on a resident, linear, for FigureMaker::Make. Measured on captures of the game that show the same
// resident in the same shirt: white cloth and skin at 22:19 and 07:37, over what they are at 14:16. (The light
// of the ground, Light::Flat, is three times darker at night: the game lights its people apart.)
std::array<float, 3> TintOf(std::optional<DayPart> part);

// ---- Who walks, and their pictures -------------------------------------------------------------------

struct Costume {
    std::uint32_t id = 0; // in the keys of its pictures; never used again for another sheet
    std::uint32_t slot = 0;
    std::uint64_t look = 0; // digest of what it is drawn from
    std::shared_ptr<const FigureSheet> sheet;
    static constexpr std::size_t Most = 63;
    std::size_t Pictures() const { return sheet ? sheet->walk.size() + 1 : 0; } // the last one stands
    std::uint64_t All() const { return (std::uint64_t{1} << Pictures()) - 1; }  // a bit each
};
struct Cast {
    std::uint64_t island = 0; // everyone starts anew when it changes
    Gait gait;
    std::vector<Costume> costumes; // of who is outside, and of who is not for now: ready when they come out
    bool Has(std::uint32_t slot) const; // [LIVE]
    std::size_t Bytes() const;
};

// One resident who may walk: those with a house, an outfit and a portrait.
struct Candidate {
    const Resident* resident = nullptr;
    const Picture* portrait = nullptr; // null: never seen
    std::uint64_t look = 0;
    bool out = false; // [LIVE] the game has them outside now
};
// Whose figure is drawn, at most `most`, as indexes in `all` in order. Those who are outside first, and among
// them those who were there already (ours: nobody is replaced at each save); then, if there is room, the others,
// for when they come out.
std::vector<std::size_t> Choose(std::span<const Candidate> all, std::span<const std::uint32_t> before,
                                std::size_t most = MaxWalkers);

// Makes a Cast on a worker. It keeps the body, its walk and the sheets that can serve again.
class Casting {
public:
    // Null: no figure can be drawn at all (the map keeps its markers), or `stop`.
    std::shared_ptr<const Cast> Make(std::uint64_t which_island, std::span<const Candidate> all,
                                     const Catalog& catalog, const CatalogReader& read,
                                     const AstcDecoder& astc, std::array<float, 3> tint, const std::atomic<bool>& stop);
    // For the log, of the last one: sheets drawn, and how long.
    int Drawn() const { return drawn_; }

private:
    std::shared_ptr<const FigureMaker> maker_;
    bool failed_ = false;
    std::shared_ptr<const Cast> last_;
    std::array<float, 3> tint_{};
    std::uint32_t id_ = 0;
    int drawn_ = 0;
};

// The key of a picture, and back.
std::string FigureKey(std::uint32_t id, std::size_t picture);
inline constexpr std::string_view FigurePrefix = "module:tlc:walker:";
inline constexpr std::string_view ProbePrefix = "module:tlc:walkerprobe:"; // Walk::Ahead

// ---- The map seen through its widget -----------------------------------------------------------------

// As the host shows a pan_zoom picture: a part of Width / zoom by Height / zoom from (left, top), in pixels of
// the widget at zoom 1.
struct Window {
    double zoom = 1, left = 0, top = 0;
    double X(double at) const { return (at - left) * zoom; } // of the widget
    double Y(double at) const { return (at - top) * zoom; }
    Window Kept() const; // inside the picture, as the host keeps it
    // Zoom, then the centre in fractions of the picture (view_*_bind).
    std::array<double, 3> Home() const;
    bool Near(const Window& o) const; // less than 2 pixels of the screen apart
};

// ---- The walk on the screen --------------------------------------------------------------------------

struct Shown {
    std::string key;         // of its picture
    int x = 0, y = 0;        // from the widget's own place
    std::uint32_t slot = 0;
};

// Tick thread, but for Sent and PictureOf.
class Walk {
public:
    // Pictures asked for at once, the repeat of "walk.a{i}" (manifest.json): all those of six residents and their bubbles.
    // Few of them are enough while nothing else is being sent.
    static constexpr std::size_t MostAhead = 256, FewAhead = 80;
    // A cast made for the island on screen. Its pictures come first (Ahead), then the map without the markers
    // of who is outside (Number), and they are drawn once that map is there (MapHere). [LIVE] The same again each time
    // someone goes in or comes out: a marker and its figure change places at once.
    void Offer(std::shared_ptr<const Cast> cast);
    void Clear(); // another island
    // The pictures to ask the host for at this tick, `most` at most: those of a cast on its way, and a part of those of
    // who is on the map, in turn and for ever. The host counts a picture as used only when it draws it, and forgets the
    // oldest ones without a word: the side nobody has shown for a while would be missing for an instant, at each step.
    // `also`: other pictures that must stay with them (the bubbles).
    void Ahead(std::vector<std::string>& keys, std::size_t most, std::span<const std::string> also = {});
    // The page of the map is back: all of the pictures may have been forgotten. Everyone stands still until the host
    // has been seen to have them all (Ready).
    void Again() { ready_ = false, Turn(0); }
    bool Ready() const { return ready_; }
    // Pictures the host asked for again, for the log: forgotten, by a page that was away or by mistake.
    int Lost() const { return lost_; }
    // The asset worker: a picture of this name was sent; what it shows.
    void Sent(std::string_view name, std::int64_t now_ms);
    const Picture* PictureOf(std::string_view name, std::shared_ptr<const Cast>& keep) const;
    // Every tick, before Ahead. Both as the clock of Sent (Clock), in ms: what was sent `settle_ms` ago is on the host's page.
    void Step(std::int64_t now_ms, std::int64_t settle_ms);
    // [LIVE] A reading of the game, at `now_ms`, of the clock of Step.
    void Read(std::span<const live::Who> people, const live::Reading& reading, std::int64_t now_ms) { track_.Take(people, reading, now_ms); }
    void Home() { track_.Clear(); } // [LIVE] the game shows a room: what its list says is not the island's
    std::vector<std::uint32_t> Outside() const { return track_.Outside(clock_); } // [LIVE] at the last Step
    // [LIVE] Who is outside and has no figure: another cast is needed.
    std::vector<std::uint32_t> Missing() const;
    // Whose markers the map leaves out, as a number: 0, nobody's.
    std::uint32_t Number() const { return next_ ? next_->number : on_ ? on_->number : 0; }
    // A cast is on its way while another one walks.
    bool Changing() const { return on_ && coming_; }
    void MapHere(std::uint32_t number);
    const Cast* On() const { return on_ ? on_->cast.get() : nullptr; }
    std::uint32_t OnNumber() const { return on_ ? on_->number : 0; } // [LIVE] of the map on screen
    // [LIVE] Who has no marker on the map of that number, by slot; any thread. Nobody: not known any more.
    std::vector<std::uint32_t> Out(std::uint32_t number) const;

    // [LIVE] They are where the game has them, a moment ago (live::Track): nothing here makes them walk.
    void Advance(std::int64_t now_ms);
    const std::vector<Stroller>& Now() const { return now_; }
    const Stroller* Find(std::uint32_t slot) const;
    // Under a tap at (x, y) of the widget.
    std::optional<std::uint32_t> At(const Window& w, double x, double y, float reach = TouchPx) const;
    // Those of which a part is in the frame, north first. Keeps its memory.
    void Figures(const Window& w, std::vector<Shown>& out) const;
    // The bubble beside the marker of a home: the widget's place for its middle; nullopt: out of the frame.
    // `lift`: thoughts::Float at this moment.
    static std::optional<std::pair<int, int>> BubbleAt(const Window& w, const MarkerSpot& home, int lift);
    // The same for the strokes (signs.h): right over the head.
    static std::optional<std::pair<int, int>> SignAt(const Window& w, float x, float top); // in cells
    // The size of the picture, in thousandths of BubbleSide.
    static int BubbleScale(double zoom);

private:
    struct Scene { // [LIVE]
        std::shared_ptr<const Cast> cast;
        std::vector<std::uint32_t> out; // whose figures are drawn and whose markers are not, by slot
        std::uint32_t number = 0;
    };
    std::optional<Scene> on_, next_; // on the screen; its map is on its way
    std::shared_ptr<const Cast> coming_; // its pictures are on their way
    std::uint32_t number_ = 0;
    live::Track track_;
    std::vector<Stroller> now_;
    // The turn of their pictures. The host looks one tick in two or less, so a part stays asked for: after Again, until a
    // picture of one pixel asked for behind it, under a name never used, was sent (its queue is in order, one at a time:
    // what came before is there); then PartStays.
    void Turn(std::size_t from);
    static constexpr std::int64_t PartStays = 250, ProbeAgain = 1000; // ms, ours; the queue was full: another name
    bool ready_ = true;
    std::size_t turn_ = 0;                   // the first picture of the part
    std::int64_t clock_ = 0, settle_ = 0, turn_since_ = -1; // of Step; -1: from the next one
    std::uint32_t probe_ = 0, probe_first_ = 1; // the last name given, the first one of this part
    std::atomic<int> lost_{0};
    mutable std::mutex mutex_; // what follows
    std::uint32_t probe_sent_ = 0;
    std::int64_t probe_at_ = 0;
    std::array<std::shared_ptr<const Cast>, 3> known_; // the last ones offered
    std::array<Scene, 8> scenes_;                      // [LIVE] the last ones, without their cast
    std::unordered_map<std::uint32_t, std::uint64_t> sent_; // by Costume::id, a bit each
    std::int64_t last_sent_ = 0;
};

// [LIVE] The head of a figure as a marker, for its bubble: where the marker of a home has its balloon (ours).
inline MarkerSpot HeadOf(const Stroller& s) { return {s.x, s.y - FigureCells * 0.62f / MapSquash, 1.6f, 1.6f / MapSquash}; }

// The home under a tap at (x, y) of the widget: the one whose marker or bubble is the nearest, when the tap is on it or
// less than `reach` pixels beside. An index in `homes` (MarkerSpots); `bubbles`: whose bubble is drawn. In a shared
// home, its first resident, and for the bubble the first who has one.
struct HomeHit {
    std::size_t resident;
    double away; // from the middle of what was touched, in pixels of the screen
};
std::optional<HomeHit> HomeAt(const Window& w, std::span<const std::optional<MarkerSpot>> homes, const std::vector<bool>& bubbles,
                              double x, double y, double reach);

// ---- The visit ---------------------------------------------------------------------------------------

// Where the card goes, and where the resident arrives beside it (S/d090/fiche/notes.md: ours).
inline constexpr double VisitZoom = 3, ArriveX = 898, ArriveY = 444; // of the widget; mirrored for the other side
inline constexpr int CardSide = 572;                                 // from the card's place on the left to the right

// Frames are motion::FramesOf(now - since), now in microseconds. Tick thread.
class Visit {
public:
    // To `slot`, whose feet, or house, are at (x, y) in cells, from what the map shows. Already on a visit: the way back
    // stays the first one.
    void To(std::uint32_t slot, double x, double y, const Window& from, std::int64_t now);
    // [LIVE] They walked on: the map goes after them, the card stays on its side.
    void Follow(double x, double y, const Window& from, std::int64_t now);
    // The map goes back where it was, gliding.
    void Back(const Window& from, std::int64_t now);
    // It ends where it is: a finger moved the map.
    void Stay();
    // Another page came: the map will be where it was when its own comes back.
    void Leave();

    bool On() const { return slot_.has_value(); }
    std::optional<std::uint32_t> Slot() const { return slot_; }
    bool Gliding() const { return way_.has_value(); }
    bool Arrived() const { return slot_ && !way_; }
    bool Right() const { return right_; } // the card is on the right
    // What the map must show at this tick, nullopt: what it shows. `seen`: what the host showed one tick ago;
    // `held`: a finger is on it. Only while the page of the map is on screen.
    std::optional<Window> Step(const std::optional<Window>& seen, std::int64_t now);
    // The finger took the map elsewhere since the last call.
    bool Dragged() { return std::exchange(dragged_, false); }
    // The page of the map went away: it must be told again where it is.
    void Hidden();

private:
    struct Way {
        Window from, to;
        std::int64_t since;
    };
    std::optional<std::uint32_t> slot_;
    std::optional<Way> way_;
    std::optional<Window> back_, at_; // before the visit; where it is, until a finger moves it
    bool tell_ = false, right_ = false, dragged_ = false;
    int rest_ = 0; // ticks since the last thing told
};

} // namespace tlc::living
