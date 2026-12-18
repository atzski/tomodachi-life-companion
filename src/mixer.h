// SPDX-License-Identifier: GPL-3.0-or-later
// Requests from the host's thread, mixed by the sound thread: no lock, no allocation.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace tlc {
struct Clip {
    std::span<const std::int16_t> pcm; // mono, 48 kHz, alive as long as the player
    float gain = 1;
};

class Mixer {
public:
    static constexpr std::size_t Voices = 4, Queue = 8;

    // One producer (on_action and sample share the host's thread). False: full, the sound is dropped.
    bool Play(const Clip* clip) {
        if (!clip || clip->pcm.empty())
            return false;
        const auto w = write_.load(std::memory_order_relaxed);
        if (w - read_.load(std::memory_order_acquire) >= Queue)
            return false;
        queue_[w % Queue] = clip;
        write_.store(w + 1, std::memory_order_release);
        return true;
    }
    // The sound thread only. Returns whether anything is still sounding.
    bool Mix(std::int16_t* out, std::int32_t frames, int channels) {
        auto r = read_.load(std::memory_order_relaxed);
        for (const auto w = write_.load(std::memory_order_acquire); r != w; ++r) {
            auto& v = *std::ranges::max_element(voices_, {}, [](const Voice& x) { // free, else the oldest
                return x.clip ? x.at : ~std::size_t{0};
            });
            v = {queue_[r % Queue], 0};
        }
        read_.store(r, std::memory_order_release);
        bool sounding = false;
        for (std::int32_t f = 0; f < frames; ++f) {
            float sum = 0;
            for (auto& v : voices_)
                if (v.clip) {
                    sum += v.clip->pcm[v.at] * v.clip->gain;
                    sounding = true;
                    if (++v.at >= v.clip->pcm.size())
                        v.clip = nullptr;
                }
            const auto s = std::int16_t(std::clamp(sum, -32768.f, 32767.f));
            for (int c = 0; c < channels; ++c)
                *out++ = s;
        }
        return sounding;
    }
    // The sound thread only: whether a request waits for Mix.
    bool Asked() const { return read_.load(std::memory_order_relaxed) != write_.load(std::memory_order_acquire); }
    // The sound thread only: what sounds stops there. What was asked since stays asked.
    void Hush() { voices_ = {}; }
    // The sound thread only: forget what was asked and what sounds.
    void Drop() {
        Hush();
        read_.store(write_.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    struct Voice {
        const Clip* clip = nullptr;
        std::size_t at = 0;
    };
    std::array<Voice, Voices> voices_{};
    std::array<const Clip*, Queue> queue_{};
    std::atomic<std::uint32_t> write_{0}, read_{0};
};
} // namespace tlc
