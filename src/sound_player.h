// SPDX-License-Identifier: GPL-3.0-or-later
// The companion's own sound output: the host offers none. One thread of ours owns an AAudio stream,
// mixed by the system with the game's: it opens it at the first sound, writes, and closes it once quiet.
// Blocking writes and no AAudio callback on purpose: the host unloads this module with dlclose, and
// AAudio.h warns that callbacks may still be running after release(). Here, once the thread is joined,
// nothing of the system can come back into our code.
// AAudio is API 26 and the module is built for 24: every function is asked by name, none is linked.
// Away from Android there is no output: Play does nothing.
#pragma once
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#include <dlfcn.h>
#include <sys/resource.h>
#include <unistd.h>
#else
struct AAudioStreamStruct;
struct AAudioStreamBuilderStruct;
using AAudioStream = AAudioStreamStruct;
using AAudioStreamBuilder = AAudioStreamBuilderStruct;
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <semaphore>
#include <string>
#include <system_error>
#include <thread>
#include <type_traits>

#include "mixer.h"
#include "sounds.h"

namespace tlc {
// The functions of libaaudio.so we use; the tests give their own.
struct AudioApi {
    static constexpr std::int32_t Ok = 0, Pcm16 = 1, LowLatency = 12, Game = 14; // AAudio.h, checked below
    std::int32_t (*create)(AAudioStreamBuilder**) = nullptr;
    void (*rate)(AAudioStreamBuilder*, std::int32_t) = nullptr;
    void (*channels)(AAudioStreamBuilder*, std::int32_t) = nullptr;
    void (*format)(AAudioStreamBuilder*, std::int32_t) = nullptr;
    void (*performance)(AAudioStreamBuilder*, std::int32_t) = nullptr;
    void (*usage)(AAudioStreamBuilder*, std::int32_t) = nullptr; // API 28: may be absent
    std::int32_t (*open)(AAudioStreamBuilder*, AAudioStream**) = nullptr;
    std::int32_t (*remove)(AAudioStreamBuilder*) = nullptr;
    std::int32_t (*start)(AAudioStream*) = nullptr;
    std::int32_t (*stop)(AAudioStream*) = nullptr;
    std::int32_t (*close)(AAudioStream*) = nullptr;
    std::int32_t (*write)(AAudioStream*, const void*, std::int32_t, std::int64_t) = nullptr;
    std::int32_t (*burst)(AAudioStream*) = nullptr;
    std::int32_t (*size)(AAudioStream*, std::int32_t) = nullptr;
    std::int32_t (*xruns)(AAudioStream*) = nullptr; // may be absent: only for the log
};

#ifdef __ANDROID__
static_assert(AudioApi::Ok == AAUDIO_OK && AudioApi::Pcm16 == AAUDIO_FORMAT_PCM_I16 &&
              AudioApi::LowLatency == AAUDIO_PERFORMANCE_MODE_LOW_LATENCY && AudioApi::Game == AAUDIO_USAGE_GAME);

inline bool SystemAudio(AudioApi& api) {
    void* const lib = dlopen("libaaudio.so", RTLD_NOW); // a public library of the NDK; kept, as the process keeps it
    if (!lib)
        return false;
    const auto get = [lib](auto& f, const char* name) {
        f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(lib, name));
        return f != nullptr;
    };
    get(api.usage, "AAudioStreamBuilder_setUsage");
    get(api.xruns, "AAudioStream_getXRunCount");
    return get(api.create, "AAudio_createStreamBuilder") && get(api.rate, "AAudioStreamBuilder_setSampleRate") &&
           get(api.channels, "AAudioStreamBuilder_setChannelCount") && get(api.format, "AAudioStreamBuilder_setFormat") &&
           get(api.performance, "AAudioStreamBuilder_setPerformanceMode") &&
           get(api.open, "AAudioStreamBuilder_openStream") && get(api.remove, "AAudioStreamBuilder_delete") &&
           get(api.start, "AAudioStream_requestStart") && get(api.stop, "AAudioStream_requestStop") &&
           get(api.close, "AAudioStream_close") && get(api.write, "AAudioStream_write") &&
           get(api.burst, "AAudioStream_getFramesPerBurst") && get(api.size, "AAudioStream_setBufferSizeInFrames");
}
#endif

// All ours, to be tuned on the console.
struct SoundSetup {
    using Milliseconds = std::chrono::milliseconds;
#ifdef __ANDROID__
    bool (*audio)(AudioApi&) = &SystemAudio;
#else
    bool (*audio)(AudioApi&) = nullptr; // no output: no thread either
#endif
    Milliseconds idle{2000};     // of silence, then the stream is closed
    Milliseconds patience{1000}; // an output that takes nothing for that long will not
    Milliseconds wait{50};       // of one write: what the end of the module may have to wait for
    std::array<Milliseconds, 3> again{Milliseconds{2000}, Milliseconds{10000}, Milliseconds{30000}}; // after a failure
};

class SoundPlayer {
public:
    using Setup = SoundSetup;
    static constexpr int Rate = int(SoundBank::Rate), Channels = 2;
    static constexpr int Block = Rate / 200; // 5 ms

    explicit SoundPlayer(const Setup& setup = {}) : setup_{setup} {
        if (!setup_.audio)
            return;
        try {
            thread_ = std::thread{[this] { Run(); }};
        } catch (const std::system_error&) { // no thread left: no sound, nothing else changes
        }
    }
    // The worker that calls LoadNext must be joined before. Bounded: one write, then AAudio's stop and close.
    ~SoundPlayer() {
        stop_ = true;
        wake_.release();
        if (thread_.joinable())
            thread_.join();
    } // then the sounds go: nobody plays them any more
    SoundPlayer(const SoundPlayer&) = delete;
    SoundPlayer& operator=(const SoundPlayer&) = delete;

    // The host's thread only (on_action and sample share it): two atomics and a semaphore, never waits. A
    // sound that is not read yet, or asked while eight others wait, is not played.
    void Play(Sound sound) {
        if (thread_.joinable() && mixer_.Play(bank_.Get(sound)))
            wake_.release();
    }

    // A worker, one archive of the game at each call (SoundBank::LoadNext). Whether to call again.
    bool LoadNext(const SoundReader& read, const SoundLog& log) { return bank_.LoadNext(read, log); }
    const SoundBank& Bank() const { return bank_; }

    // The host's thread: a line for the log when the output starts to work, stops working, or crackles for
    // the first time; nullopt nearly always. The sound thread itself never calls the host.
    std::optional<std::string> News() {
        if (!news_.load(std::memory_order_relaxed) || !news_.exchange(false, std::memory_order_acquire))
            return std::nullopt;
        char line[160];
        std::snprintf(line, sizeof line, works_.load() ? "TLC sound: output ready, result %d, burst %d, buffer %d, opened %d, failed %d, xruns %d"
                                                  : "TLC sound: no output for now, result %d, burst %d, buffer %d, opened %d, failed %d, xruns %d",
                      error_.load(), burst_.load(), size_.load(),
                      opened_.load(), failures_.load(), xruns_.load());
        return line;
    }

private:
    using Clock = std::chrono::steady_clock;
    enum class End { Quiet, Lost, Dead }; // Lost: it played, then went away. Dead: it takes nothing

    void Run() {
#ifdef __ANDROID__
        setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), -16); // ANDROID_PRIORITY_AUDIO; refused: the normal one
#endif
        bool loaded = false;
        std::size_t failed = 0;
        auto not_before = Clock::time_point::min();
        while (!stop_) {
            if (!mixer_.Asked())
                wake_.acquire();
            while (wake_.try_acquire()) {} // several sounds, one waking
            if (stop_)
                break;
            if (!mixer_.Asked())
                continue;
            if (Clock::now() < not_before) {
                mixer_.Drop(); // a sound seconds late is worse than none
                continue;
            }
            loaded = loaded || setup_.audio(api_);
            AAudioStream* const s = loaded ? Open() : nullptr;
            const End end = s ? Feed(s) : End::Dead;
            if (s) {
                CountXruns(s);
                api_.stop(s);
                api_.close(s);
            }
            if (end != End::Dead) {
                failed = 0;
                mixer_.Hush(); // headphones out: not the rest of it on the speaker. What was asked since is played
                continue;
            }
            mixer_.Drop();
            not_before = Clock::now() + setup_.again[std::min(failed++, setup_.again.size() - 1)];
            ++failures_;
            Tell(false);
        }
    }

    // Until it is quiet for long enough, lost, or the module ends.
    End Feed(AAudioStream* s) {
        const int idle = int(setup_.idle.count() * Rate / 1000 / Block);
        std::array<std::int16_t, std::size_t(Block) * Channels> block;
        bool taken = false;
        for (int quiet = 0; quiet < idle;) {
            quiet = mixer_.Mix(block.data(), Block, Channels) ? 0 : quiet + 1;
            auto since = Clock::now();
            for (int done = 0; done < Block;) {
                if (stop_)
                    return End::Quiet;
                const auto n = api_.write(s, &block[std::size_t(done) * Channels], Block - done,
                                          std::chrono::nanoseconds{setup_.wait}.count());
                if (n < 0 || n > Block - done) {
                    error_ = n;
                    return taken ? End::Lost : End::Dead;
                }
                if (n == 0) { // not started yet, or its buffer is full: not an error
                    if (Clock::now() - since >= setup_.patience)
                        return End::Dead;
                    std::this_thread::sleep_for(std::chrono::milliseconds{1}); // when the write did not wait itself
                    continue;
                }
                since = Clock::now();
                done += n;
            }
            if (!taken) {
                taken = true;
                Tell(true);
            }
        }
        return End::Quiet;
    }

    AAudioStream* Open() {
        AAudioStreamBuilder* b = nullptr;
        error_ = api_.create(&b);
        if (error_ != AudioApi::Ok || !b)
            return nullptr;
        api_.rate(b, Rate); // the system converts for the device
        api_.channels(b, Channels);
        api_.format(b, AudioApi::Pcm16);
        api_.performance(b, AudioApi::LowLatency);
        if (api_.usage)
            api_.usage(b, AudioApi::Game); // the media volume, like the game
        AAudioStream* s = nullptr; // shared by default: never take the output from the game
        error_ = api_.open(b, &s);
        api_.remove(b);
        if (error_ != AudioApi::Ok || !s)
            return nullptr;
        ++opened_;
        burst_ = api_.burst(s);
        size_ = api_.size(s, std::max(std::clamp(burst_.load(), 0, Rate) * 2, Rate / 50)); // 20 ms at least (ours)
        error_ = api_.start(s);
        if (error_ == AudioApi::Ok)
            return s;
        api_.close(s);
        return nullptr;
    }

    void CountXruns(AAudioStream* s) {
        const int n = api_.xruns ? api_.xruns(s) : 0;
        if (n <= 0)
            return;
        if (xruns_.fetch_add(n) == 0)
            news_.store(true, std::memory_order_release);
    }
    void Tell(bool works) { // only a change is news, not every opening
        if (told_ == works)
            return;
        told_ = works;
        works_ = works;
        news_.store(true, std::memory_order_release);
    }

    const Setup setup_;
    SoundBank bank_;
    Mixer mixer_;
    AudioApi api_;             // the sound thread only
    std::optional<bool> told_; // the sound thread only
    std::atomic<bool> stop_{false}, news_{false}, works_{false};
    std::atomic<int> error_{0}, burst_{0}, size_{0}, opened_{0}, failures_{0}, xruns_{0};
    std::counting_semaphore<> wake_{0};
    std::thread thread_; // last: everything above is ready when it starts
};
} // namespace tlc
