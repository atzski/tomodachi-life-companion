// SPDX-License-Identifier: GPL-3.0-or-later
// The sounds (src/sound_files.*, mixer.h, sounds.*, sound_player.h), with sounds of our own and an
// output of our own. [SOUND] owns this file.

namespace sound_test {

using tlc::Outcome;
using tlc::Sound;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

// ---- Files of our own ----------------------------------------------------------------------------
void Le(Bytes& b, std::size_t at, std::uint32_t v, int n) {
    if (b.size() < at + std::size_t(n))
        b.resize(at + std::size_t(n));
    for (int i = 0; i < n; ++i)
        b[at + std::size_t(i)] = std::uint8_t(v >> (8 * i));
}

// A BWAV whose channels all hold `data`, with one pair of coefficients (a, b).
Bytes Bwav(int channels, std::uint32_t frames, const Bytes& data, int codec = 1, int a = 0, int b = 0,
           std::uint32_t rate = 48000) {
    Bytes out{'B', 'W', 'A', 'V', 0xFF, 0xFE};
    Le(out, 0xC, 0, 2);
    Le(out, 0xE, std::uint32_t(channels), 2);
    const auto start = 0x10 + 0x4C * std::size_t(channels);
    out.resize(start);
    for (int c = 0; c < channels; ++c) {
        const auto at = 0x10 + 0x4C * std::size_t(c);
        Le(out, at, std::uint32_t(codec), 2);
        Le(out, at + 4, rate, 4);
        Le(out, at + 8, frames, 4);
        Le(out, at + 0xC, frames, 4);
        Le(out, at + 0x10, std::uint32_t(a), 2);
        Le(out, at + 0x12, std::uint32_t(b), 2);
        Le(out, at + 0x30, std::uint32_t(start + data.size() * std::size_t(c)), 4);
        Le(out, at + 0x34, std::uint32_t(start + data.size() * std::size_t(c)), 4);
    }
    for (int c = 0; c < channels; ++c)
        out.insert(out.end(), data.begin(), data.end());
    return out;
}
Bytes Pcm16(std::initializer_list<int> samples) {
    Bytes out;
    for (const int s : samples)
        Le(out, out.size(), std::uint32_t(s), 2);
    return out;
}
Bytes Bars(const std::vector<std::pair<std::string_view, Bytes>>& files) {
    Bytes out{'B', 'A', 'R', 'S', 0, 0, 0, 0, 0xFF, 0xFE, 1, 2};
    const auto n = files.size();
    Le(out, 12, std::uint32_t(n), 4);
    out.resize(16 + 12 * n);
    for (std::size_t i = 0; i < n; ++i) {
        Le(out, 16 + 4 * i, tlc::SoundHash(files[i].first), 4);
        Le(out, 16 + 4 * n + 8 * i + 4, std::uint32_t(out.size()), 4);
        out.insert(out.end(), files[i].second.begin(), files[i].second.end());
    }
    return out;
}
// A sound told from the others by its value, `frames` long.
Bytes Tone(int value, std::uint32_t frames = 480) {
    Bytes data;
    for (std::uint32_t i = 0; i < frames; ++i)
        Le(data, data.size(), std::uint32_t(value), 2);
    return Bwav(1, frames, data, 0);
}
int ToneOf(Sound s) { return 100 * (int(s) + 1); }

using Samples = std::vector<std::int16_t>;

void TestFiles() {
    CHECK(tlc::SoundHash("123456789") == 0xCBF43926u); // the check value of CRC-32

    // Without prediction a sample is its 4 bits times 1 << shift: 16 here, then 1 in the second frame.
    const Bytes plain{0x04, 0x1F, 0x70, 0x80, 0, 0, 0, 0x02, /* 14 samples */ 0x00, 0x30};
    auto pcm = tlc::DecodeBwav(Bwav(1, 15, plain));
    CHECK(pcm && pcm->rate == 48000 && pcm->mono == Samples({16, -16, 112, 0, -128, 0, 0, 0, 0, 0, 0, 0, 0, 32, 3}));
    // Coefficient 1 (2048): each adds to the one before. 2 and -1: the slope itself grows.
    const Bytes steps{0x00, 0x11, 0x11, 0, 0, 0, 0, 0};
    pcm = tlc::DecodeBwav(Bwav(1, 6, steps, 1, 2048));
    CHECK(pcm && pcm->mono == Samples({1, 2, 3, 4, 4, 4}));
    pcm = tlc::DecodeBwav(Bwav(1, 6, steps, 1, 4096, -2048));
    CHECK(pcm && pcm->mono == Samples({1, 3, 6, 10, 14, 18}));
    const Bytes loud{0x0F, 0x77, 0x88, 0, 0, 0, 0, 0}; // out of range: held at the end of it
    pcm = tlc::DecodeBwav(Bwav(1, 4, loud, 1, 2048));
    CHECK(pcm && pcm->mono == Samples({32767, 32767, -32768, -32768}));

    auto stereo = Bwav(2, 2, Pcm16({1000, -1000}), 0);
    pcm = tlc::DecodeBwav(stereo);
    CHECK(pcm && pcm->mono == Samples({1000, -1000}));
    Le(stereo, stereo.size() - 2, 500, 2);
    pcm = tlc::DecodeBwav(stereo);
    CHECK(pcm && pcm->mono == Samples({1000, -250})); // averaged

    // Refused, never guessed.
    auto bad = Bwav(1, 14, plain);
    Le(bad, 0xC, 1, 2); // only the start of the sound is there
    CHECK(!tlc::DecodeBwav(bad));
    CHECK(!tlc::DecodeBwav(Bwav(1, 14, plain, 2))); // another codec
    CHECK(!tlc::DecodeBwav(Bwav(1, 0, plain)));
    CHECK(!tlc::DecodeBwav(Bwav(1, 17, plain))); // one sample more than its bytes
    CHECK(!tlc::DecodeBwav(Bwav(1, 0xFFFFFFFF, plain)));
    CHECK(!tlc::DecodeBwav(Bwav(3, 14, plain)));

    const auto bars = Bars({{"one", Tone(1, 4)}, {"two", Bwav(1, 15, plain)}});
    const auto two = tlc::FindInBars(bars, "two");
    CHECK(two && tlc::DecodeBwav(*two) && tlc::DecodeBwav(*two)->mono.size() == 15);
    CHECK(!tlc::FindInBars(bars, "three"));

    // Cut anywhere, or any byte changed: nothing read outside (AddressSanitizer; each cut has its own
    // memory, so that one byte too far is seen).
    for (std::size_t n = 0; n < bars.size(); ++n) {
        const Bytes cut{bars.begin(), bars.begin() + std::ptrdiff_t(n)};
        for (const std::string_view name : {"one", "two"}) {
            const auto at = tlc::FindInBars(cut, name);
            const auto got = at ? tlc::DecodeBwav(*at) : std::nullopt;
            CHECK(!got || name == "one"); // the last one is never whole
        }
    }
    for (std::size_t i = 0; i < bars.size(); ++i)
        for (const int v : {0x00, 0x01, 0x7F, 0x80, 0xFF}) {
            auto hurt = bars;
            hurt[i] = std::uint8_t(v);
            for (const std::string_view name : {"one", "two"})
                if (const auto at = tlc::FindInBars(hurt, name))
                    (void)tlc::DecodeBwav(*at);
        }
}

// ---- What sounds when ----------------------------------------------------------------------------
// Every "action" of the manifest, as it is in the project.
std::set<std::string> ManifestActions() {
    const auto root = std::filesystem::path{__FILE__}.parent_path().parent_path();
    std::ifstream f(root / "package/dualscreen/manifest.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>{f}, {}};
    std::set<std::string> out;
    constexpr std::string_view Key = "\"action\"";
    for (auto at = text.find(Key); at != std::string::npos; at = text.find(Key, at)) {
        const auto open = text.find('"', at + Key.size()), end = text.find('"', open + 1);
        if (open == std::string::npos || end == std::string::npos)
            break;
        if (const auto name = text.substr(open + 1, end - open - 1); !name.starts_with("pad.press.")) // the rules of the game's keys
            out.insert(name);
        at = end;
    }
    return out;
}

void TestTable() {
    // A new action: one line in the Table of src/sounds.cpp, silent on purpose or not.
    const auto actions = ManifestActions();
    CHECK(actions.size() >= 40 && actions.contains("tab"));
    for (const auto& a : actions)
        if (!tlc::FindActionSound(a))
            ++failures, std::printf("FAIL the action \"%s\" of the manifest has no row in src/sounds.cpp\n", a.c_str());

    using S = std::optional<Sound>;
    CHECK(tlc::SoundOf("tab", Outcome::Done) == S{Sound::Category});
    CHECK(!tlc::SoundOf("tab", Outcome::Refused)); // the same tab again
    CHECK(tlc::SoundOf("map_tap", Outcome::Done) == S{Sound::Card});
    CHECK(!tlc::SoundOf("map_tap", Outcome::Refused)); // the sea
    CHECK(tlc::SoundOf("rel_tap", Outcome::Moved) == S{Sound::Centre});
    CHECK(tlc::SoundOf("build_tool", Outcome::Refused) == S{Sound::Refused});
    CHECK(tlc::FindActionSound("logo_skip"));
    for (const auto o : {Outcome::Nothing, Outcome::Done, Outcome::Moved, Outcome::Closed, Outcome::Refused}) {
        CHECK(!tlc::SoundOf("logo_skip", o));
        CHECK(!tlc::SoundOf("not_an_action", o));
    }
    for (const auto& a : actions) {
        CHECK(!tlc::SoundOf(a, Outcome::Nothing));
        if (a.ends_with("_close") || a == "page_home")
            CHECK(tlc::SoundOf(a, Outcome::Done) == S{Sound::Close});
    }
    tlc::UnknownActions unknown;
    CHECK(!unknown.Say("tab") && !unknown.Say("logo_skip"));
    CHECK(unknown.Say("not_an_action") && !unknown.Say("not_an_action") && unknown.Say("another"));
    int said = 0;
    for (int i = 0; i < 100; ++i)
        said += unknown.Say("more" + std::to_string(i));
    CHECK(said == 14); // 16 in all
}

// ---- The game's archives, with our sounds --------------------------------------------------------
using Files = std::map<std::string, Bytes>;
Files Game() {
    const auto entry = [](Sound s) { return std::pair{tlc::SoundName(s), Tone(ToneOf(s))}; };
    Files out;
    out["Sound/Resource/System_Static.Product.100.bars.zs"] =
        Zstd(Bars({entry(Sound::Category), entry(Sound::Choose), entry(Sound::Page), entry(Sound::Tool), entry(Sound::Centre),
                   entry(Sound::Unlock), entry(Sound::Refused)}));
    out["Sound/Resource/Mii_Static.bars.zs"] = Zstd(Bars({entry(Sound::Card), entry(Sound::Close)}));
    out["Sound/Resource/Demo_Static.Product.100.bars.zs"] = Zstd(Bars({entry(Sound::Enter), entry(Sound::Logo)}));
    return out;
}
tlc::SoundReader Reader(const Files& files) {
    return [&files](const std::string& path) {
        const auto at = files.find(path);
        return at == files.end() ? std::nullopt : std::optional{at->second};
    };
}
template <typename T> // SoundBank or SoundPlayer
std::vector<std::string> LoadAll(T& into, const Files& files) {
    std::vector<std::string> said;
    int calls = 1;
    while (into.LoadNext(Reader(files), [&](const char* line) { said.emplace_back(line); }) && calls < 10)
        ++calls;
    CHECK(calls == 3);
    return said;
}
int Has(const tlc::SoundBank& bank, Sound s) { // its value, 0 when it is not there
    const auto* clip = bank.Get(s);
    return clip && clip->gain == 1 && !clip->pcm.empty() ? clip->pcm[0] : 0;
}

void TestBank() {
    tlc::SoundBank bank;
    CHECK(!bank.Get(Sound::Category) && !bank.Get(Sound::Count));
    const auto game = Game();
    CHECK(bank.LoadNext(Reader(game), {}));
    CHECK(bank.Get(Sound::Category) && !bank.Get(Sound::Close)); // each archive as soon as it is read
    tlc::SoundBank whole;
    CHECK(LoadAll(whole, game).empty());
    for (std::size_t i = 0; i < tlc::SoundCount; ++i)
        CHECK(Has(whole, Sound(i)) == ToneOf(Sound(i)) && whole.Get(Sound(i))->pcm.size() == 480);

    // An update: its own number first, and what it does not carry from 1.0.0.
    auto updated = game;
    const std::string version = "a\nb\n104\n";
    updated["System/RegionLangMask.txt"] = Bytes(version.begin(), version.end());
    updated["Sound/Resource/System_Static.Product.104.bars.zs"] = Zstd(Bars({{tlc::SoundName(Sound::Category), Tone(7)}}));
    tlc::SoundBank newer;
    CHECK(LoadAll(newer, updated).empty());
    CHECK(Has(newer, Sound::Category) == 7 && Has(newer, Sound::Choose) == ToneOf(Sound::Choose));
    // Only in the game without its update.
    Files base;
    for (const auto& [path, bytes] : game)
        base["base:" + path] = bytes;
    tlc::SoundBank older;
    CHECK(LoadAll(older, base).empty() && Has(older, Sound::Close) == ToneOf(Sound::Close));

    // One archive missing, one damaged: the rest sounds, one line for each.
    auto broken = game;
    broken.erase("Sound/Resource/Mii_Static.bars.zs");
    broken["Sound/Resource/Demo_Static.Product.100.bars.zs"].resize(100);
    tlc::SoundBank part;
    const auto said = LoadAll(part, broken);
    CHECK(said.size() == 2 && said[0] == "TLC sounds not found, silent: SE_UI_Open, SE_UI_Close");
    CHECK(Has(part, Sound::Tool) && !part.Get(Sound::Card) && !part.Get(Sound::Logo));
    // Another rate would sound at the wrong pitch.
    auto slow = game;
    slow["Sound/Resource/Mii_Static.bars.zs"] = Zstd(Bars({{tlc::SoundName(Sound::Card), Bwav(1, 2, Pcm16({1, 2}), 0, 0, 0, 32000)},
                                                           {tlc::SoundName(Sound::Close), Tone(5)}}));
    tlc::SoundBank other;
    CHECK(LoadAll(other, slow).size() == 1 && !other.Get(Sound::Card) && Has(other, Sound::Close) == 5);
    tlc::SoundBank none;
    CHECK(LoadAll(none, {}).size() == 3);
}

// ---- The mix -------------------------------------------------------------------------------------
void TestMixer() {
    const Samples ramp{1, 2, 3, 4, 5, 6, 7}, loud(6, 30000);
    const tlc::Clip a{ramp, 1}, b{loud, 1}, half{loud, .5f}, empty{};
    using Out = std::array<std::int16_t, 8>;
    tlc::Mixer m;
    Out out{};
    CHECK(!m.Play(nullptr) && !m.Play(&empty) && !m.Asked());
    CHECK(!m.Mix(out.data(), 4, 2));
    CHECK(m.Play(&a) && m.Asked());
    CHECK(m.Mix(out.data(), 4, 2) && !m.Asked());
    CHECK((out == Out{1, 1, 2, 2, 3, 3, 4, 4})); // as it is, on both sides
    CHECK(m.Mix(out.data(), 4, 2) && (out == Out{5, 5, 6, 6, 7, 7, 0, 0}));
    CHECK(!m.Mix(out.data(), 4, 2) && out[0] == 0);
    CHECK(m.Play(&a) && m.Play(&half) && m.Mix(out.data(), 1, 2) && out[0] == 15001);
    m.Hush();
    CHECK(m.Play(&b) && m.Play(&b) && m.Mix(out.data(), 1, 2) && out[0] == 32767); // held, never wrapped
    m.Drop();
    CHECK(!m.Mix(out.data(), 4, 2));
    int taken = 0;
    for (int i = 0; i < 20; ++i)
        taken += m.Play(&a);
    CHECK(taken == int(tlc::Mixer::Queue));
    CHECK(m.Mix(out.data(), 1, 2) && out[0] == int(tlc::Mixer::Voices)); // the oldest give way
}

// ---- An output of our own ------------------------------------------------------------------------
struct Device {
    std::mutex lock;
    int late = 0;           // ms between the start and the first frame taken from the buffer
    int refuse = 0;         // openings that fail
    long long lose_at = -1; // frames after which the output goes away, once
    bool missing = false;   // no library
    bool impatient = false; // its write returns at once
    int opens = 0, streams = 0;
    Samples heard; // what really went out, left side, silence included
} device;
struct Stream {
    Clock::time_point start;
    Samples written;
    int room = 0;
    bool started = false;
    std::size_t Played() const { // device.lock held
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count() - device.late * 1000LL;
        return us <= 0 || !started ? 0 : std::size_t(std::min(static_cast<long long>(written.size()), us * 48 / 1000));
    }
};
Stream* Of(AAudioStream* s) { return reinterpret_cast<Stream*>(s); }

std::int32_t Open(AAudioStreamBuilder*, AAudioStream** s) {
    std::scoped_lock l{device.lock};
    ++device.opens;
    if (device.refuse > 0) {
        --device.refuse;
        return -1; // any negative value is an error
    }
    ++device.streams;
    *s = reinterpret_cast<AAudioStream*>(new Stream);
    return 0;
}
std::int32_t Close(AAudioStream* s) {
    std::scoped_lock l{device.lock};
    auto& w = Of(s)->written;
    device.heard.insert(device.heard.end(), w.begin(), w.begin() + std::ptrdiff_t(Of(s)->Played()));
    --device.streams;
    delete Of(s);
    return 0;
}
std::int32_t Write(AAudioStream* s, const void* from, std::int32_t frames, std::int64_t ns) {
    const auto* p = static_cast<const std::int16_t*>(from);
    const auto end = Clock::now() + std::chrono::nanoseconds{ns};
    for (std::int32_t done = 0;;) {
        {
            std::scoped_lock l{device.lock};
            auto& w = Of(s)->written;
            if (device.lose_at >= 0 && static_cast<long long>(w.size()) >= device.lose_at) {
                device.lose_at = -1;
                return -1;
            }
            const auto room = std::ptrdiff_t(Of(s)->room) - std::ptrdiff_t(w.size() - Of(s)->Played());
            for (auto k = std::min<std::ptrdiff_t>(room, frames - done); k > 0; --k, ++done) {
                CHECK(p[2 * done] == p[2 * done + 1]);
                w.push_back(p[2 * done]);
            }
            if (done == frames || device.impatient)
                return done;
        }
        if (Clock::now() >= end)
            return done;
        std::this_thread::sleep_for(1ms);
    }
}

bool Audio(tlc::AudioApi& api) {
    if (std::scoped_lock l{device.lock}; device.missing)
        return false;
    static int builder;
    api.create = [](AAudioStreamBuilder** b) -> std::int32_t {
        *b = reinterpret_cast<AAudioStreamBuilder*>(&builder);
        return 0;
    };
    api.rate = [](AAudioStreamBuilder*, std::int32_t v) { CHECK(v == 48000); };
    api.channels = [](AAudioStreamBuilder*, std::int32_t v) { CHECK(v == 2); };
    api.format = [](AAudioStreamBuilder*, std::int32_t v) { CHECK(v == tlc::AudioApi::Pcm16); };
    api.performance = [](AAudioStreamBuilder*, std::int32_t) {};
    api.usage = [](AAudioStreamBuilder*, std::int32_t v) { CHECK(v == tlc::AudioApi::Game); };
    api.remove = [](AAudioStreamBuilder*) -> std::int32_t { return 0; };
    api.open = &Open;
    api.start = [](AAudioStream* s) -> std::int32_t {
        Of(s)->start = Clock::now();
        Of(s)->started = true;
        return 0;
    };
    api.stop = [](AAudioStream*) -> std::int32_t { return 0; };
    api.close = &Close;
    api.write = &Write;
    api.burst = [](AAudioStream*) -> std::int32_t { return 192; };
    api.size = [](AAudioStream* s, std::int32_t n) -> std::int32_t { return Of(s)->room = n; };
    return true;
}

void Reset() {
    std::scoped_lock l{device.lock};
    CHECK(device.streams == 0); // all were closed
    device.late = device.refuse = device.opens = 0;
    device.lose_at = -1;
    device.missing = device.impatient = false;
    device.heard.clear();
}
template <typename F>
bool Until(F&& f) {
    for (const auto end = Clock::now() + 10s; Clock::now() < end; std::this_thread::sleep_for(2ms)) {
        std::scoped_lock l{device.lock};
        if (f())
            return true;
    }
    return false;
}
// Closed: everything that will be heard is in device.heard.
bool Closed(int opens) {
    return Until([&] { return device.opens >= opens && device.streams == 0; });
}
int Heard(int value) {
    std::scoped_lock l{device.lock};
    return int(std::ranges::count(device.heard, std::int16_t(value)));
}

void TestPlayer() {
    const auto game = Game();
    tlc::SoundPlayer::Setup quick;
    quick.audio = &Audio;
    quick.idle = 150ms;
    quick.again = {200ms, 400ms, 600ms};

    // Away from Android: no output, no thread, nothing to wait for.
    {
        tlc::SoundPlayer none;
        LoadAll(none, game);
        none.Play(Sound::Category);
        CHECK(none.Bank().Get(Sound::Category) && !none.News());
    }
    // Whole, however late the output starts; its write waits, or returns 0 at once.
    for (const int late : {0, 90, 150, 900})
        for (const bool impatient : {false, true}) {
            Reset();
            device.late = late, device.impatient = impatient;
            tlc::SoundPlayer p{quick};
            p.Play(Sound::Choose); // not read yet: nothing, and the output stays shut
            LoadAll(p, game);
            p.Play(Sound::Choose);
            CHECK(Closed(1));
            CHECK(device.opens == 1 && Heard(ToneOf(Sound::Choose)) == 480);
            const auto news = p.News();
            CHECK(news && news->starts_with("TLC sound: output ready") && !p.News());
            p.Play(Sound::Page); // opened again for the next one
            CHECK(Closed(2) && Heard(ToneOf(Sound::Page)) == 480 && !p.News());
        }
    // Headphones out while it plays: the rest is not heard, the next sound is, on the new output.
    {
        Reset();
        device.lose_at = 240;
        tlc::SoundPlayer p{quick};
        LoadAll(p, game);
        p.Play(Sound::Choose);
        CHECK(Closed(1));
        CHECK(Heard(ToneOf(Sound::Choose)) <= 240);
        p.Play(Sound::Page);
        CHECK(Closed(2) && Heard(ToneOf(Sound::Page)) == 480 && Heard(ToneOf(Sound::Choose)) <= 240);
    }
    // An output that refuses, then returns: silent in between, never for good.
    {
        Reset();
        device.refuse = 4;
        tlc::SoundPlayer p{quick};
        LoadAll(p, game);
        const auto begin = Clock::now();
        bool back = false;
        while (!back && Clock::now() - begin < 15s) {
            p.Play(Sound::Category);
            std::this_thread::sleep_for(20ms);
            std::scoped_lock l{device.lock};
            back = device.streams > 0;
        }
        CHECK(back && Clock::now() - begin >= 1800ms); // 200 + 400 + 600 + 600: not at every touch
        CHECK(Closed(5) && device.opens == 5 && Heard(ToneOf(Sound::Category)) >= 480);
    }
    // No library: the same, and one line.
    {
        Reset();
        device.missing = true;
        tlc::SoundPlayer p{quick};
        LoadAll(p, game);
        p.Play(Sound::Category);
        std::optional<std::string> news;
        CHECK(Until([&] { return (news = p.News()).has_value(); }));
        CHECK(news && news->starts_with("TLC sound: no output") && device.opens == 0);
    }
    // An output that never takes anything: given up after the patience, tried again later.
    {
        Reset();
        device.late = 1'000'000;
        auto brief = quick;
        brief.patience = 100ms;
        tlc::SoundPlayer p{brief};
        LoadAll(p, game);
        p.Play(Sound::Logo);
        CHECK(Closed(1) && Heard(ToneOf(Sound::Logo)) == 0);
        {
            std::scoped_lock l{device.lock};
            device.late = 0;
        }
        std::this_thread::sleep_for(300ms);
        p.Play(Sound::Close);
        CHECK(Closed(2) && Heard(ToneOf(Sound::Close)) == 480);
    }
    // The end of the module at any moment: soon, and everything closed.
    for (const int after : {0, 1, 5, 20, 60, 171, 400}) {
        Reset();
        device.late = after % 2 ? 900 : 0;
        auto p = std::make_unique<tlc::SoundPlayer>(quick);
        LoadAll(*p, game);
        p->Play(Sound::Choose);
        p->Play(Sound::Close);
        std::this_thread::sleep_for(std::chrono::milliseconds{after});
        const auto t = Clock::now();
        p.reset();
        CHECK(Clock::now() - t < 500ms); // one write of 50 ms, and room for a busy PC
    }
    // Read by a worker while the host asks, as in the module.
    {
        Reset();
        tlc::SoundPlayer p{quick};
        std::atomic<bool> done{false};
        std::thread worker{[&] {
            LoadAll(p, game);
            done = true;
        }};
        while (!done) {
            p.Play(Sound::Logo);
            p.Play(Sound::Category);
        }
        worker.join();
        CHECK(Until([&] { return device.streams == 0; }));
        p.Play(Sound::Logo);
        CHECK(Closed(1));
    }
    Reset();
}

// ---- The player's own game -----------------------------------------------------------------------
// The peak the game's tool wrote beside each sound (AMTA, measured): ours must be
// the same, one channel at a time. `out`: a folder outside the project for raw samples.
void CheckRealSounds(const char* romfs, const char* out = nullptr) {
    const tlc::SoundReader read = [&](const std::string& path) -> std::optional<Bytes> {
        std::ifstream f(std::filesystem::path{romfs} / path, std::ios::binary);
        return f ? std::optional{Bytes{std::istreambuf_iterator<char>{f}, {}}} : std::nullopt;
    };
    tlc::SoundBank bank;
    const auto t = Clock::now();
    while (bank.LoadNext(read, [](const char* line) { ++failures, std::printf("FAIL %s\n", line); })) {}
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
    std::size_t bytes = 0;
    for (const auto* file : {"System_Static.Product.100", "Mii_Static", "Demo_Static.Product.100"}) {
        const auto packed = read(std::string{"Sound/Resource/"} + file + ".bars.zs");
        const auto bars = packed ? tlc::ZstdDecode(*packed, 64u << 20) : std::nullopt;
        if (!bars)
            continue; // another version of the game: said above if a sound is missing
        const auto u32 = [&](std::size_t at) {
            std::uint32_t v = 0;
            for (std::size_t k = 0; k < 4 && at + k < bars->size(); ++k)
                v |= std::uint32_t{(*bars)[at + k]} << (8 * k);
            return v;
        };
        const std::size_t n = u32(12);
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t s = 0; s < tlc::SoundCount; ++s) {
                const std::string name{tlc::SoundName(Sound(s))};
                const auto* clip = bank.Get(Sound(s));
                if (!clip || u32(16 + 4 * i) != tlc::SoundHash(name))
                    continue;
                const std::size_t amta = u32(16 + 4 * n + 8 * i), bwav = u32(16 + 4 * n + 8 * i + 4);
                const auto bits = u32(amta + u32(amta + 0x10) + 4); // +0x38 with one channel, +0x3C with two
                float stored;
                std::memcpy(&stored, &bits, 4);
                const int channels = int(u32(bwav + 0xE) & 0xFFFF);
                int peak = 0;
                for (int c = 0; c < channels; ++c) { // one at a time: the same file, said to have one channel
                    Bytes one(bars->begin() + std::ptrdiff_t(bwav), bars->end());
                    one[0xE] = 1;
                    std::copy_n(bars->begin() + std::ptrdiff_t(bwav) + 0x10 + 0x4C * c, 0x4C, one.begin() + 0x10);
                    const auto pcm = tlc::DecodeBwav(one);
                    CHECK(pcm && pcm->mono.size() == clip->pcm.size() && (channels > 1 || std::ranges::equal(pcm->mono, clip->pcm)));
                    for (const int v : pcm ? pcm->mono : Samples{})
                        peak = std::max(peak, std::abs(v));
                }
                std::printf("  %-28s %6zu frames, %d channel(s), peak %.4f, stored %.4f\n", name.c_str(), clip->pcm.size(), channels,
                            peak / 32768., stored);
                CHECK(std::abs(peak / 32768. - stored) < 1e-4);
                bytes += clip->pcm.size() * 2;
                if (out)
                    std::ofstream(std::filesystem::path{out} / (name + ".pcm"), std::ios::binary)
                        .write(reinterpret_cast<const char*>(clip->pcm.data()), std::streamsize(clip->pcm.size() * 2));
            }
    }
    CHECK(bytes > 0);
    std::printf("sounds of the game: %zu bytes kept, read in %d ms\n", bytes, int(ms));
}

} // namespace sound_test

void TestSound(const char* romfs) {
    using namespace sound_test;
    TestFiles();
    TestTable();
    TestBank();
    TestMixer();
    TestPlayer();
    if (romfs)
        CheckRealSounds(romfs);
}
