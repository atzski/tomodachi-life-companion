// SPDX-License-Identifier: GPL-3.0-or-later
// A picture that could not be drawn when the host asked for it. Eden Duo asks again after 2, 4, 6 and 8 s and gives up at
// the fifth refusal (mod_module_services.cpp, GetModuleImage), but only when a frame draws the widget: since 1.4.2 a
// picture that lands repaints its own widgets, no longer the page, and a widget at rest would stay empty for good.
// "ui.again" changes then, and the widget "again" of every page, as large as the canvas and empty, has it all drawn once.
// Pure: no Eden, no clock.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace tlc {

class AskAgain {
public:
    static constexpr int Most = 5;                    // the host's
    static constexpr std::int64_t Wait = 2'000'000;   // the host's, times the refusals so far
    static constexpr std::int64_t Margin = 150'000;   // ours: its clock starts after ours
    static constexpr std::size_t Keys = 512;          // ours

    void Refused(const std::string& key, std::int64_t now) {
        if (keys_.size() >= Keys && !keys_.contains(key))
            keys_.clear();
        auto& k = keys_[key];
        ++k.times;
        k.due = k.times < Most ? now + Wait * k.times + Margin : 0;
    }
    void Came(const std::string& key) { keys_.erase(key); }
    // Once per tick: what to publish.
    std::int64_t Step(std::int64_t now) {
        bool again = false;
        for (auto& [key, k] : keys_)
            if (k.due && now >= k.due)
                k.due = 0, again = true;
        turn_ ^= again;
        return turn_;
    }

private:
    struct Key {
        int times = 0;
        std::int64_t due = 0; // 0: nothing to wait for
    };
    std::unordered_map<std::string, Key> keys_;
    bool turn_ = false;
};

} // namespace tlc
