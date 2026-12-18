// SPDX-License-Identifier: GPL-3.0-or-later
// Stands in for the module in front of a page with its own files (src/page_kit.h): what the page publishes
// is kept in maps, its pictures can be drawn from the game's files. For tests/test_build.inc, test_shop.inc,
// test_studio.inc, test_logo.inc, test_news.inc.

namespace page_test {

class Tick final : public tlc::PageTick {
public:
    std::map<std::string, std::int64_t> ints;
    std::map<std::string, double> floats, values; // values: what Value() answers
    std::map<std::string, std::string> texts;
    std::vector<std::string> log;
    std::string tag = "#1";
    bool here = true, moving = false;
    std::string away; // the pictures whose key has this in it have not come
    int opened = -1, woken = 0;
    std::optional<tlc::Position> located;
    tlc::pad::Driver* driver = nullptr; // [PAD]

    Tick() {
        now = 1'000'000;
        shown = art = true;
        generation = 1;
    }
    // The next tick, `us` later: what was published is forgotten, as by the host.
    void Next(std::int64_t us = 16'667) {
        now += us;
        ints.clear(), floats.clear(), texts.clear();
        moving = false;
    }
    void I64(const char* name, std::int64_t value) override { ints[name] = value; }
    void F64(const char* name, double value) override { floats[name] = value; }
    void Text(const char* name, const std::string& value) override { texts[name] = value; }
    void Alpha(const char* name, int alpha) override { ints[name] = shown ? std::clamp(alpha, 0, 255) : 0; }
    void Moving(bool m) override { moving |= m; }
    double Value(const char* name) override { return values.contains(name) ? values[name] : std::nan(""); }
    bool Here(const std::string& key) const override { return here && (away.empty() || key.find(away) == std::string::npos); }
    std::string Tag() const override { return tag; }
    void Open(int page) override { opened = page; }
    void Locate(const tlc::Position& cell) override { located = cell; }
    std::optional<std::uint32_t> gone_to; // [JOURNAL]
    bool GoTo(std::uint32_t slot) override { return gone_to = slot, true; }
    std::uint64_t face = 0; // of everyone
    bool lives = true;      // the save shown is the one the page read
    std::uint64_t FaceKey(std::uint32_t) const override { return face; }
    bool Lives(std::uint32_t, const std::string&) const override { return lives; }
    tlc::pad::Driver* Pad() override { return driver; }
    void Wake() override { ++woken; }
    void Log(const char* line) override { log.emplace_back(line); }
};

} // namespace page_test
