// SPDX-License-Identifier: GPL-3.0-or-later
// [LOGO] The module against a host as strict as Eden Duo 1.4.2 (7ccf38ac76): mod_module_services.cpp for the pictures (one
// worker, 128 waiting, 4 landed at most before they are taken, a refused one again after 2, 4, 6, 8 s then never,
// 64 MB kept), motion_test::HostScreen for what a frame draws again: only that is asked for.
namespace strict_test {

using Steady = std::chrono::steady_clock;

struct Host {
    FakeHost host;
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    void* inst = nullptr;
    motion_test::HostScreen screen{motion_test::Layout};
    Steady::time_point start = Steady::now(), next = start;
    unsigned ticks = 0;
    inline static std::atomic<int> first_ms{0}, title_ms{0}; // more time for the first file read, and for the title's
    inline static std::atomic<bool> no_title{false};       // the title's cannot be read, for a while

    struct Failed {
        Steady::time_point at;
        int attempts = 0;
    };
    struct Kept {
        std::size_t bytes = 0;
        unsigned used = 0;
    };
    std::mutex mutex; // all below
    std::condition_variable_any cv;
    std::deque<std::string> queue;
    std::set<std::string> pending;
    std::map<std::string, Failed> failed;
    std::map<std::string, std::size_t> completed;
    std::map<std::string, Kept> cache;
    std::size_t bytes = 0;
    int refused = 0;
    std::jthread worker;

    explicit Host(const std::filesystem::path& romfs) {
        host.UseRomfs(romfs);
        static const auto read = host.api.read_romfs;
        host.api.read_romfs = [](void* u, const char* path, std::uint64_t off, void* out, std::size_t n) {
            if (out)
                std::this_thread::sleep_for(std::chrono::milliseconds(first_ms.exchange(0)));
            const bool title = std::string_view{path}.find("Common_Title_00") != std::string_view::npos;
            if (title && no_title)
                return std::size_t(0);
            if (out && title)
                std::this_thread::sleep_for(std::chrono::milliseconds(title_ms.exchange(0)));
            return read(u, path, off, out, n);
        };
        inst = api->create(&host.api, "{}");
        eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH)->configure(inst, &host.save);
        EdenDsmodHostExtensions base{};
        base.struct_size = sizeof base;
        base.decode_astc = &EdenAstc;
        ext->configure(inst, &base);
        host.UseTextures();
        eden_dsmod_get_texture_extensions(EDEN_DSMOD_TEXTURE_EXT_VERSION, EDEN_DSMOD_TEXTURE_EXT_HASH)->configure(inst, &host.textures);
        screen.here.emplace();
        screen.asks = [this](const std::string& key) { Ask(key); };
        worker = std::jthread{[this](std::stop_token stop) {
            std::deque<Received> drawn;
            while (!stop.stop_requested()) {
                std::string key;
                {
                    std::unique_lock lock{mutex};
                    if (!cv.wait(lock, stop, [&] { return !queue.empty() && completed.size() < 4; }))
                        return;
                    key = std::move(queue.front()), queue.pop_front();
                }
                auto& pic = drawn.emplace_back(); // freed at the end: the next one is asked for at once, as on the console
                const bool ok = ext->load_image(inst, &host.api, key.c_str(), &pic, &Sink) && pic.w;
                std::scoped_lock lock{mutex};
                if (ok) {
                    completed[key] = std::size_t(pic.w) * pic.h * 4, failed.erase(key);
                } else {
                    pending.erase(key), ++refused;
                    failed[key].at = Steady::now(), ++failed[key].attempts;
                }
            }
        }};
    }
    ~Host() {
        worker.request_stop(), worker.join();
        api->destroy(inst);
    }
    int Ms() const { return int(std::chrono::duration_cast<std::chrono::milliseconds>(Steady::now() - start).count()); }
    void Ask(const std::string& key) { // GetModuleImage
        std::scoped_lock lock{mutex};
        if (!key.starts_with("module:"))
            return;
        if (const auto it = cache.find(key); it != cache.end()) {
            it->second.used = ticks;
            return;
        }
        if (const auto it = failed.find(key); it != failed.end())
            if (it->second.attempts >= 5 || Steady::now() - it->second.at < std::chrono::seconds(2 * it->second.attempts))
                return;
        if (pending.size() >= 128 || !pending.insert(key).second)
            return;
        queue.push_back(key), cv.notify_one();
    }
    void Drain() { // DrainModuleImages
        std::map<std::string, std::size_t> ready;
        {
            std::scoped_lock lock{mutex};
            ready.swap(completed);
            for (const auto& [key, size] : ready) {
                pending.erase(key);
                while (bytes + size > 64u * 1024 * 1024 && !cache.empty()) {
                    const auto old = std::ranges::min_element(cache, {}, [](const auto& c) { return c.second.used; });
                    bytes -= old->second.bytes, screen.here->erase(old->first), cache.erase(old);
                }
                bytes += size, cache[key] = {size, ticks};
            }
        }
        for (const auto& [key, size] : ready)
            screen.Land(key);
        if (!ready.empty())
            cv.notify_all();
    }
    void Tick(bool window = true) {
        motion_test::WaitTick(next);
        host.ints.clear(), host.texts.clear(), host.floats.clear();
        api->sample(inst, &host.api);
        Drain();
        if (++ticks % 2 == 0 && window)
            screen.Draw(host.page, host.ints, host.texts, Ms());
    }
};

// 0.11.0 on the console, 17 December: one start out of one showed plain yellow until the island. The save arrived while
// the game's art was being opened in another language; the pictures asked for until both agreed were refused, and this
// host asks again only for what it draws again. `unreadable`: refused for another reason, for a moment.
void TestLogoShown(const std::filesystem::path& dir, const std::filesystem::path& romfs, int lock, bool unreadable) {
    std::map<std::string, Bytes> files;
    for (const char* name : {"Player.sav", "Mii.sav", "Map.sav"})
        files[name] = Slurp(dir / name);
    Host h{romfs};
    h.first_ms = 700, h.no_title = unreadable;
    h.host.page = "logo", h.host.numbers["@flag:page.lock"] = lock;
    h.host.Put(files);
    const Bytes black(tlc::FrameBytes), island = context_test::Hud();
    h.host.frame = &black, h.host.refuse = EDEN_DSMOD_TEXTURE_NOT_FOUND;
    h.start = h.next = Steady::now();
    constexpr int Lit = 3300, Played = 8000; // the first picture of the game 3.3 s after the first tick, as measured
    int seen = -1, left = -1, refused = 0;
    while (h.Ms() < Played + 3000 && left < 0) {
        h.host.refuse = h.Ms() < Lit ? EDEN_DSMOD_TEXTURE_NOT_FOUND : 0;
        h.host.frame = h.Ms() < Played ? &black : &island;
        if (h.Ms() > 2500)
            h.no_title = false;
        h.Tick();
        const auto sign = h.screen.Shown("logo.sign");
        if (seen < 0 && sign && sign->tint > 0 && !sign->key.empty())
            seen = h.Ms();
        if (h.host.ints["nav.tab"] != tlc::nav::Logo)
            left = h.Ms();
    }
    {
        std::scoped_lock lock_{h.mutex};
        refused = h.refused;
    }
    CHECK(seen > Lit && seen < Lit + 4000 * Slow && left > Played);
    CHECK(h.host.Logged("TLC logo all-here") && h.host.Logged("TLC logo leaves-game-played"));
    std::printf("logo, strict host, lock %d%s: %d refused, whole after %d ms, the island after %d ms\n", lock, unreadable ? ", unreadable for a while" : "", refused, seen, left);
    h.no_title = false;
}

} // namespace strict_test
