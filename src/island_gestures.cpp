// SPDX-License-Identifier: GPL-3.0-or-later
#include "island_gestures.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>

namespace tlc::gestures {

using namespace pad;
using pad::Picture; // not tlc::Picture

namespace {

struct Dab {
    int x, y, r, g, b;
};
bool Is(const std::uint8_t* p, const Dab& d, int tolerance) {
    return std::abs(p[0] - d.r) <= tolerance && std::abs(p[1] - d.g) <= tolerance && std::abs(p[2] - d.b) <= tolerance;
}
const std::uint8_t* At(const std::uint8_t* frame, int x, int y) { return frame + (std::size_t(y) * 1920 + std::size_t(x)) * 4; }
int RowY(int line) { return int(float(MenuY) + MenuStep * float(line)); }

// Points of the icons of the lines 1 to 4, y from the line's middle. Measured on four captures and nine images of the
// film, not under the hand, which makes the icon move. No other line
// has more than 7 of the houses' (the gear), nor more than half of the others'.
constexpr int IconTolerance = 32;
constexpr std::array<std::array<Dab, 10>, 4> Icons{{
    {{{1404, 16, 248, 101, 55}, {1382, 16, 248, 103, 58}, {1436, -10, 254, 102, 51}, {1386, -16, 254, 102, 52}, {1432, 14, 251, 103, 53}}},
    {{{1414, 19, 1, 38, 59}, {1416, 13, 3, 40, 52}, {1408, -19, 254, 254, 255}, {1412, 5, 0, 40, 64}, {1408, 1, 0, 35, 66},
      {1402, -15, 255, 252, 251}, {1416, 25, 3, 37, 62}, {1410, -5, 3, 34, 61}}},
    {{{1406, 27, 0, 35, 60}, {1424, -11, 1, 36, 69}, {1434, 1, 0, 33, 55}, {1404, -15, 0, 37, 61},
      {1408, 9, 0, 32, 61}, {1416, 27, 0, 33, 63}, {1406, 19, 0, 38, 63}, {1392, -23, 3, 120, 173}, {1412, -15, 0, 39, 68}}},
    {{{1428, 8, 6, 121, 197}, {1388, -6, 0, 124, 193}, {1390, 4, 0, 124, 193}, {1390, -12, 0, 123, 192}, {1396, 12, 2, 123, 190},
      {1430, 22, 23, 80, 103}, {1426, 0, 0, 121, 198}, {1424, -16, 0, 126, 193}}},
}};
constexpr std::uint8_t AllIcons = 0b11110;
// The four are where they must be; the one under the hand moves, and is taken as it is.
bool InOrder(const Menu& menu) { return menu.line && (menu.icons | ((1 << *menu.line) & AllIcons)) == AllIcons; }

constexpr Screens Scene = In(Screen::Island, Screen::OnMii);

void Append(std::vector<Step>& to, std::vector<Step> more) {
    to.insert(to.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
}
using Steps = std::function<std::vector<Step>()>;
// Once there, the list closed (mii_list.cpp, Leave): the hand on them, the footer says so, then `next`. Not so: not a key.
std::function<std::vector<Step>()> ThenOnThem(const SightPtr& sight, Steps next) {
    return [sight, next = std::move(next)] {
        sight->arm = Sight::Arm::Mii;
        std::vector<Step> steps{See(In(Screen::OnMii), Scene | In(Screen::Unknown), HandLimit)};
        Append(steps, next());
        return steps;
    };
}

// One line of the menu, or one disc, at a time: read again before each key.
Step ToLine(Line line, const SightPtr& sight, int rounds, Us settle) {
    return Ask([line, sight, rounds](const Picture& p, Driver& d) {
        if (p.screen == Screen::MenuLine)
            return Verdict::Next;
        if (p.screen != Screen::XMenu || sight->sample != p.sample || !InOrder(sight->menu))
            return Verdict::Wait; // a line is missing, or it is another menu: not a key, and the plan ends by its time
        const int by = int(line) - *sight->menu.line;
        if (rounds == 0 || by == 0)
            return Verdict::Stop;
        return d.Then(Owner::Gesture, {Tap(by > 0 ? Key::Down : Key::Up, In(Screen::XMenu)), ToLine(line, sight, rounds - 1, LineSettle)})
                   ? Verdict::Next
                   : Verdict::Stop;
    }, In(Screen::XMenu, Screen::MenuLine, Screen::Unknown, Screen::Island), StepLimit, settle);
}
Step ToDisc(Gift gift, const SightPtr& sight, Owner owner, int rounds, Us settle) {
    return Ask([gift, sight, owner, rounds](const Picture& p, Driver& d) {
        if (p.screen == Screen::GiftDisc)
            return Verdict::Next;
        if (p.screen != Screen::Unknown || sight->sample != p.sample || !sight->discs.there || !sight->discs.under)
            return Verdict::Wait; // never all three, or others: the plan ends by its time, the player chooses
        const int by = int(gift) - int(*sight->discs.under);
        if (rounds == 0 || by == 0)
            return Verdict::Stop;
        return d.Then(owner, {Tap(by > 0 ? Key::Right : Key::Left, In(Screen::Unknown)), ToDisc(gift, sight, owner, rounds - 1, LineSettle)})
                   ? Verdict::Next
                   : Verdict::Stop;
    }, In(Screen::MiiTouch, Screen::Unknown, Screen::GiftDisc), StepLimit, settle);
}

} // namespace

Menu ReadMenu(const std::uint8_t* frame) {
    Menu out;
    int pale = 0, teal = 0; // the light band under the hand; the first line's own colour while the game asks for it
    for (int n = 0; n < MenuLines; ++n) {
        int light = 0, green = 0, all = 0;
        for (const int dy : {-38, -34, -30, 30, 34, 38}) // above and under the words, however long
            for (int x = 1480; x < 1800; x += 8, ++all) {
                const auto* p = At(frame, x, RowY(n) + dy);
                light += p[0] >= 235 && p[1] >= 195 && p[2] > 60;
                green += p[0] < 70 && p[1] > 150 && p[2] > 150;
            }
        if (light * 10 >= all * 7)
            ++pale, out.line = n;
        else if (n == 0 && green * 10 >= all * 7)
            ++teal;
        else if (light * 5 >= all)
            pale = MenuLines; // on its way from one line to the next
    }
    if (pale == 0 && teal == 1)
        out.line = 0;
    else if (pale != 1)
        out.line.reset();
    for (std::size_t i = 0; i < Icons.size(); ++i) {
        const int middle = RowY(int(i) + 1);
        int count = 0, right = 0;
        for (const auto& d : Icons[i])
            if (d.x)
                ++count, right += Is(At(frame, d.x, middle + d.y), d, IconTolerance);
        if (right + 1 >= count)
            out.icons |= std::uint8_t(1u << (i + 1));
    }
    return out;
}

static Foot FootAt(const std::uint8_t* frame, int along) {
    // Common_Footer_00 / L_Key_00: a white disc whose letter is a hole. Film, A at five moments, B at seven.
    static constexpr std::array<std::pair<int, int>, 12> Disc{{{72, 994}, {84, 994}, {66, 1000}, {92, 1000}, {60, 1008}, {98, 1008},
                                                               {58, 1012}, {100, 1012}, {60, 1018}, {100, 1018}, {70, 1028}, {88, 1028}}};
    static constexpr std::array<std::pair<int, int>, 7> OnlyA{{{72, 1000}, {70, 1004}, {90, 1004}, {78, 1010}, {74, 1022}, {80, 1022}, {84, 1024}}};
    static constexpr std::array<std::pair<int, int>, 4> OnlyB{{{78, 1008}, {78, 1018}, {84, 1018}, {68, 1020}}};
    static constexpr std::array<std::pair<int, int>, 4> Never{{{78, 1006}, {78, 1014}, {70, 1010}, {86, 1014}}};
    const auto least = [&](const std::pair<int, int>& p) {
        const auto* c = At(frame, p.first + along, p.second);
        return std::min({c[0], c[1], c[2]});
    };
    const auto white = [&](const auto& p) { return least(p) >= 236; };
    const auto hole = [&](const auto& p) { return least(p) <= 226; };
    if (std::ranges::count_if(Disc, white) < 11 || !std::ranges::all_of(Never, hole))
        return Foot::None;
    if (std::ranges::all_of(OnlyA, white) && std::ranges::all_of(OnlyB, hole))
        return Foot::A;
    // Three of the four: one is half covered in a room. The letter is an A's hole everywhere else.
    return std::ranges::count_if(OnlyB, white) >= 3 && std::ranges::all_of(OnlyA, hole) ? Foot::B : Foot::None;
}
Foot ReadFoot(const std::uint8_t* frame) { return FootAt(frame, 0); }
bool ReadGrab(const std::uint8_t* frame) {
    constexpr int AfterBack = 132; // FILM: "B, back" is that wide, the same in both images measured
    const auto first = ReadFoot(frame);
    return first == Foot::A || (first == Foot::B && FootAt(frame, AfterBack) == Foot::A);
}

bool ReadNamePlate(const std::uint8_t* frame) {
    // Island_Main_00 / W_MiiName_00, its least width; the name is in the middle, between y 70 and 110. Film.
    static constexpr std::array<Dab, 10> Plate{{{800, 90, 254, 241, 199}, {1108, 90, 254, 241, 199}, {830, 60, 254, 241, 199},
                                                {1080, 60, 254, 241, 199}, {860, 46, 254, 241, 199}, {960, 48, 254, 241, 199},
                                                {1050, 46, 254, 241, 199}, {860, 134, 254, 241, 199}, {960, 132, 254, 241, 199},
                                                {1050, 134, 254, 241, 199}}};
    return std::ranges::all_of(Plate, [&](const Dab& d) { return Is(At(frame, d.x, d.y), d, 14); });
}

bool ReadCarry(const std::uint8_t* frame) {
    static constexpr std::array<std::pair<int, int>, 12> Faces{{{1640, 950}, {1640, 974}, {1698, 984}, {1634, 964}, {1656, 1024},
                                                                {1700, 1022}, {1718, 990}, {1686, 970}, {1698, 996}, {1690, 1024},
                                                                {1714, 986}, {1642, 952}}};
    static constexpr std::array<std::pair<int, int>, 6> Never{{{1656, 982}, {1686, 960}, {1672, 964}, {1782, 1030}, {1766, 1010}, {1824, 1006}}};
    const auto least = [&](const std::pair<int, int>& p) {
        const auto* c = At(frame, p.first, p.second);
        return std::min({c[0], c[1], c[2]});
    };
    return std::ranges::count_if(Faces, [&](const auto& p) { return least(p) >= 238; }) >= 11 &&
           std::ranges::count_if(Never, [&](const auto& p) { return least(p) <= 236; }) >= 5;
}

Discs ReadDiscs(const std::uint8_t* frame) {
    static constexpr std::array<int, 3> X{1280, 1518, 1760};
    constexpr int Y = 965;
    // Inside their edge, clear of the icon, of the hand and of the dot of what is new.
    static constexpr std::array<std::pair<int, int>, 9> Edge{{{-67, 12}, {-67, -12}, {-62, -29}, {-44, -52}, {-23, -64}, {0, -68},
                                                              {-12, 67}, {-34, 59}, {-52, 44}}};
    static constexpr std::array<std::array<Dab, 8>, 3> Drawn{{
        {{{1248, 953, 252, 207, 26}, {1250, 973, 252, 210, 26}, {1312, 995, 0, 39, 62}, {1280, 935, 255, 205, 25}, {1300, 993, 0, 39, 63},
          {1318, 981, 0, 35, 65}, {1254, 933, 249, 209, 24}, {1294, 983, 0, 37, 66}}},
        {{{1528, 953, 17, 61, 133}, {1564, 991, 2, 124, 192}, {1548, 989, 0, 37, 66}, {1532, 959, 0, 39, 69}, {1536, 971, 0, 127, 192},
          {1546, 955, 8, 129, 190}, {1560, 957, 1, 38, 61}, {1540, 943, 2, 34, 62}}},
        {{{1772, 935, 0, 32, 76}, {1790, 975, 0, 38, 63}, {1738, 983, 244, 122, 69}, {1802, 967, 0, 39, 56}, {1778, 957, 0, 39, 75},
          {1766, 993, 0, 37, 62}, {1788, 953, 243, 116, 76}, {1712, 941, 0, 37, 62}}},
    }};
    Discs out;
    int icons = 0, cream = 0, yellow = 0;
    for (std::size_t i = 0; i < X.size(); ++i) {
        icons += std::ranges::count_if(Drawn[i], [&](const Dab& d) { return Is(At(frame, d.x, d.y), d, IconTolerance); }) >= 7;
        int pale = 0, bright = 0;
        for (const auto& [dx, dy] : Edge) {
            const auto* p = At(frame, X[i] + dx, Y + dy);
            const bool warm = p[0] >= 242 && p[1] >= 210;
            pale += warm && p[2] >= 182 && p[2] <= 225, bright += warm && p[2] < 178;
        }
        if (bright >= 6)
            ++yellow, out.under = Gift(i);
        else
            cream += pale >= 7;
    }
    out.there = icons == 3 && yellow + cream == 3;
    if (!out.there || yellow != 1)
        out.under.reset();
    return out;
}

void Sight::Read(const std::uint8_t* frame, Picture& picture, bool busy) {
    sample = picture.sample, screen = picture.screen;
    foot = Foot::None, grab = plate = carry = false, menu = {}, discs = {};
    if (!busy)
        arm = Arm::None;
    if (!frame)
        return;
    if (screen == Screen::Island)
        foot = ReadFoot(frame), grab = ReadGrab(frame), plate = ReadNamePlate(frame);
    else if (screen == Screen::XMenu && arm == Arm::Line)
        menu = ReadMenu(frame);
    else if (screen == Screen::Unknown && (arm == Arm::Mii || arm == Arm::Carried))
        carry = ReadCarry(frame);
    else if (screen == Screen::Unknown && arm == Arm::Gift)
        discs = ReadDiscs(frame);
    Judge(picture);
}
void Sight::Judge(Picture& picture) const {
    if (screen == Screen::Island && arm == Arm::Mii && grab)
        picture.screen = Screen::OnMii;
    else if (screen == Screen::Unknown && carry && (arm == Arm::Mii || arm == Arm::Carried))
        picture.screen = arm == Arm::Mii ? Screen::Carrying : Screen::Island;
    else if (screen == Screen::XMenu && arm == Arm::Line && InOrder(menu) && menu.line == int(line))
        picture.screen = Screen::MenuLine;
    else if (screen == Screen::Unknown && arm == Arm::Gift && discs.there && discs.under == gift)
        picture.screen = Screen::GiftDisc;
}

std::uint64_t MatterOf(const Resident& r, bool talks) {
    if (!talks)
        return 0;
    const std::uint64_t mixed = (std::uint64_t(r.trouble.value_or(1)) << 32) ^ r.trouble_end.value_or(0);
    return mixed ? mixed : 1;
}

int Tour::Left(const std::vector<Person>& people) const {
    return int(std::ranges::count_if(people, [&](const Person& p) {
        const Key key{p.slot, p.matter};
        return p.matter && !seen_.contains(key) && !missed_.contains(key);
    }));
}

Tour::Choice Tour::Next(const std::vector<Person>& people, std::optional<std::uint32_t> after) {
    Choice out;
    out.any = std::ranges::any_of(people, [](const Person& p) { return p.matter != 0; });
    out.left = Left(people);
    const auto pick = [&](const Person& p) {
        going_ = Key{p.slot, p.matter};
        out.go = p.slot, --out.left;
        return out;
    };
    const auto open = [&](const Person& p) {
        const Key key{p.slot, p.matter};
        return p.matter && !seen_.contains(key) && !missed_.contains(key);
    };
    if (out.left > 0) {
        if (failed_) // the one we did not reach, once more
            for (const auto& p : people)
                if (open(p) && *failed_ == Key{p.slot, p.matter})
                    return pick(p);
        std::size_t from = 0;
        for (const auto& who : {after, last_})
            if (const auto it = std::ranges::find_if(people, [&](const Person& p) { return who == p.slot; }); it != people.end()) {
                from = std::size_t(it - people.begin()) + 1;
                break;
            }
        for (std::size_t i = 0; i < people.size(); ++i)
            if (const auto& p = people[(from + i) % people.size()]; open(p))
                return pick(p);
    }
    for (const auto& p : people)
        out.missed += p.matter && missed_.contains(Key{p.slot, p.matter});
    seen_.clear(), missed_.clear(), failed_.reset(), going_.reset();
    return out;
}

void Tour::Ended(bool arrived, bool by_player) {
    if (!going_)
        return;
    const Key key = *going_;
    going_.reset();
    if (arrived) {
        seen_.insert(key), last_ = key.first;
        failed_.reset();
    } else if (!by_player) {
        if (failed_ == key)
            missed_.insert(key), last_ = key.first, failed_.reset();
        else
            failed_ = key;
    }
}

std::vector<Step> Meet(const std::shared_ptr<Meeting>& meeting, mii_list::Start from, const SightPtr& sight, bool second) {
    // The plan holds the meeting; the journeys only a weak link to it, as it holds them.
    const std::weak_ptr<Meeting> weak = meeting;
    meeting->first->then = ThenOnThem(sight, [weak, sight, second]() -> std::vector<Step> {
        Step grab = Hold(Key::A, In(Screen::OnMii), GrabTicks);
        grab.through = Scene | In(Screen::Unknown, Screen::Carrying);
        return {grab, Ask([sight, weak, second, refused = std::make_shared<int>(0)](const Picture& p, Driver& d) {
            const auto meeting = weak.lock();
            if (!meeting)
                return Verdict::Stop;
            if (p.screen != Screen::Carrying) // the first time, the game explains itself: the player's OK
                return Has(Scene, p.screen) && ++*refused > mii_list::RefusedLooks ? Verdict::Stop : Verdict::Wait;
            meeting->held = true;
            if (!second || !meeting->second)
                return Verdict::Done;
            sight->arm = Sight::Arm::Carried;
            std::vector<Step> steps{See(In(Screen::Island), In(Screen::Carrying, Screen::Unknown), HandLimit)};
            Append(steps, mii_list::Plan(meeting->second, mii_list::Start::Place));
            return d.Then(Owner::GoTo, std::move(steps)) ? Verdict::Next : Verdict::Stop;
        }, Scene | In(Screen::Unknown, Screen::Carrying), HandLimit)};
    });
    if (meeting->second)
        meeting->second->then = [weak] {
            if (const auto meeting = weak.lock())
                meeting->near = true;
            return std::vector<Step>{};
        };
    return mii_list::Plan(meeting->first, from);
}

std::vector<Step> FacingFor(Sheet what, const SightPtr& sight, Owner owner) {
    const Screens facing = In(Screen::MiiTouch);
    if (!what.gift)
        return {Tap(Key::Y, facing)};
    sight->arm = Sight::Arm::Gift, sight->gift = *what.gift;
    return {Tap(Key::X, facing), ToDisc(*what.gift, sight, owner, 3, DiscSettle), Tap(Key::A, In(Screen::GiftDisc)),
            See(In(Screen::Drawer, Screen::MiiList), In(Screen::GiftDisc, Screen::Unknown))}; // a name there is read as in the list
}

std::vector<Step> VisitFor(Sheet what, const std::shared_ptr<mii_list::Journey>& journey, mii_list::Start from, const SightPtr& sight) {
    journey->then = ThenOnThem(sight, [what, sight] {
        return std::vector<Step>{Tap(Key::A, In(Screen::OnMii)), Ask([what, sight](const Picture& p, Driver& d) {
            if (p.screen != Screen::MiiTouch)
                return Verdict::Wait;
            return d.Then(Owner::GoTo, FacingFor(what, sight, Owner::GoTo)) ? Verdict::Next : Verdict::Stop;
        }, Scene | In(Screen::Unknown, Screen::Wipe, Screen::MiiTouch), TalkLimit, TalkSettle)};
    });
    return mii_list::Plan(journey, from);
}

std::optional<std::vector<Step>> Shortcut(Line line, Screen now, const SightPtr& sight) {
    if (int(line) < int(Line::Residents) || int(line) > int(Line::Encyclopedia) || (now != Screen::Island && now != Screen::XMenu))
        return std::nullopt;
    // "Sortir de la maison", on B: in a house the fourth line is "Menu de la maison", under the same icon (FILES).
    if (line == Line::Houses && (now != Screen::Island || sight->foot == Foot::B))
        return std::nullopt;
    sight->arm = Sight::Arm::Line, sight->line = line;
    std::vector<Step> steps;
    if (now == Screen::Island)
        steps.push_back(Tap(Key::X, In(Screen::Island)));
    steps.push_back(ToLine(line, sight, MenuLines, now == Screen::Island ? MenuSettle : 0));
    steps.push_back(Tap(Key::A, In(Screen::MenuLine)));
    steps.push_back(See(Anything & ~In(Screen::XMenu, Screen::MenuLine), Anything));
    return steps;
}

std::vector<Step> Photo(const SightPtr& sight) {
    Step hold = Hold(Key::ZR, In(Screen::Island), PhotoTicks);
    hold.through = In(Screen::Island, Screen::Unknown); // the HUD goes: that is what it is for
    return {Ask([sight](const Picture& p, Driver&) {
        return p.screen == Screen::Island && sight->sample == p.sample && sight->OnSomebody() ? Verdict::Next : Verdict::Wait;
    }, In(Screen::Island, Screen::Unknown), 2500 * Ms), hold};
}

} // namespace tlc::gestures
