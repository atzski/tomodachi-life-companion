// SPDX-License-Identifier: GPL-3.0-or-later
// THE TEST PACKAGE ONLY (tools/build.py temoin): keeps pictures of the top screen, to correct the table of
// screen_context.cpp. Never compiled into the normal module (build.py checks it), never sent anywhere:
// half-size pictures (QOI) and a text of every state, in <the companion's folder>/temoin. Deleting that
// folder removes everything. The pictures may show names: they are the player's own screen.
#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "screen_context.h"

namespace tlc {

// Which pictures are worth keeping: those that show something else than every one kept of the same state since
// the game started, so a state that comes back every few seconds costs nothing. Tick thread; no file here.
class WitnessChoice {
public:
    // Ours. The unknown gets more of them; the screens the companion follows have a share nobody else takes.
    static constexpr int PerState = 20, PerKnown = 10, PerUnknown = 60, PerSession = 150, Reserved = 60;
    static constexpr std::int64_t Between = 1'500'000; // us, between two pictures of one state
    static constexpr int Wide = 32, High = 18;
    using Print = std::array<std::uint8_t, Wide * High>;

    // Seen in captures many times: nothing to learn from them.
    static constexpr bool Known(Screen s) { return NothingDone(s) && s != Screen::Splash; }
    // `us`: when; true: keep it, and it counts.
    bool Keep(const Seen& seen, const Print& print, std::int64_t us) {
        const bool changed = last_seen_ != seen;
        last_seen_ = seen;
        const bool common = Known(seen.screen) || seen.screen == Screen::Unknown;
        auto& prints = prints_[int(seen.screen) * 16 + int(seen.splash)];
        const int most = seen.screen == Screen::Unknown ? PerUnknown : common ? PerKnown : PerState;
        if (kept_ >= PerSession || (common && common_ >= PerSession - Reserved) || int(prints.size()) >= most ||
            (!changed && us - last_ < Between))
            return false;
        for (const auto& old : prints) { // different: one point in ten is of another shade
            int other = 0;
            for (std::size_t k = 0; k < old.size(); ++k)
                other += old[k] > print[k] + 24 || print[k] > old[k] + 24;
            if (other * 10 < int(old.size()))
                return false;
        }
        prints.push_back(print);
        ++kept_, common_ += common;
        last_ = us;
        return true;
    }

private:
    std::map<int, std::vector<Print>> prints_;
    std::optional<Seen> last_seen_;
    std::int64_t last_ = 0;
    int kept_ = 0, common_ = 0;
};

class Witness {
public:
    static constexpr std::size_t AllFiles = 450;
    static constexpr std::uintmax_t AllBytes = 250ull * 1024 * 1024;
    static constexpr int Width = ScreenWidth / 2, Height = ScreenHeight / 2;

    explicit Witness(std::filesystem::path folder); // empty: keeps nothing
    ~Witness();
    Witness(const Witness&) = delete;
    Witness& operator=(const Witness&) = delete;

    // Tick thread, for every reading; `rgba` is the whole picture, null when the copy failed. Reads some
    // points, and copies one pixel in four when the picture is to be kept; the rest is on our thread.
    void See(const std::uint8_t* rgba, const Seen& seen, int status, int page, std::int64_t us);
    bool Saving() const { return saving_; } // still keeping pictures

private:
    struct Job {
        std::string line;                // of the text, without its end
        std::vector<std::uint8_t> pixels; // empty: the line alone
        std::string name;                // of the picture's file
    };
    void Run();

    std::filesystem::path folder_;
    // Tick thread.
    std::optional<Seen> seen_;
    WitnessChoice choice_;
    int number_ = 0, last_status_ = 0, last_page_ = -1;
    std::int64_t start_ = 0;

    std::atomic<bool> saving_{false}, full_{false};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Job> jobs_;
    bool stop_ = false;
    std::thread thread_;
};

// The "Quite OK Image" format (qoiformat.org, its specification is in the public domain), RGB.
std::vector<std::uint8_t> QoiBytes(const std::uint8_t* rgba, int width, int height);

} // namespace tlc
