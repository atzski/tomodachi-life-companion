// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The light of the hour, on tables and models made up
// here: none of these numbers is the game's, but the hours of its clock.
namespace light_test {

using catalog_test::BymlWriter, catalog_test::Dict, catalog_test::F32, catalog_test::I32, catalog_test::List,
    catalog_test::Str, catalog_test::Value;
using Rgb = tlc::Light::Rgb;

constexpr const char* Env = "Parameter/EnvSystem/System.gfx__EnvSystem.bgyml";
std::string Range(const char* name) { return std::string("Parameter/ClockSystem/") + name + ".game__TimeRangeParam.bgyml"; }

Bytes Write(const Value& v) { return BymlWriter(false).Write(v); }
Value Color(float r, float g, float b) { return Dict({{"B", F32(b)}, {"G", F32(g)}, {"R", F32(r)}}); }

// One of the eight keys: white by day, a third of it and blue from 18:00 to 3:00. Straight curves.
Value Key(int i, const char* left_out = "", float steep = 1) {
    const bool dark = i <= 1 || i >= 6;
    std::vector<Value> line;
    for (const float v : {0.f, 0.f, 1.f, 1.f, 1.f, 1.f})
        line.push_back(F32(v));
    line.back() = F32(steep);
    line[2] = F32(-steep + 2);
    const Value curve = Dict({{"Data", List(line)}, {"MaxX", F32(1)}, {"Type", Str("Hermit2D")}});
    std::vector<std::pair<std::string, Value>> all{
        {"ColorGradingB", curve}, {"ColorGradingG", curve}, {"ColorGradingR", curve}, {"ExposureExp", F32(0)},
        {"FogColor", Color(0.1f, 0.1f, 0.2f)}, {"Hour", I32(3 * i)}, {"IrradianceIntensity", F32(1)},
        {"LightColor", dark ? Color(0.4f, 0.5f, 1) : Color(1, 1, 1)}, {"LightIntensity", F32(dark ? 3.f : 9.f)},
        {"ShadowIntensity", F32(0.5f)}, {"SkyColor", Color(0.5f, 0.6f, 1)}, {"SkyIntensity", F32(dark ? 3.f : 9.f)}};
    std::erase_if(all, [&](const auto& f) { return f.first == left_out || (i == 0 && f.first == "Hour"); });
    return Dict(all);
}
Bytes Table(int spoiled = -1, const char* left_out = "") {
    std::vector<Value> keys;
    for (int i = 0; i < 8; ++i)
        keys.push_back(Key(i, i == spoiled ? left_out : ""));
    return Write(Dict({{"SkyEnv", List(keys)}}));
}
std::map<std::string, Bytes> Files() {
    const auto begin = [](std::vector<std::pair<std::string, Value>> at) {
        return Write(Dict({{"BeginTime", Dict(std::move(at))}}));
    };
    return {{Env, Table()},
            {Range("EarlyMorning"), begin({{"Hour", I32(5)}})},
            {Range("Afternoon"), begin({{"Hour", I32(11)}, {"Minute", I32(30)}})},
            {Range("Evening"), begin({{"Hour", I32(17)}, {"Minute", I32(0)}})},
            {Range("Night"), begin({{"Hour", I32(19)}})}};
}
bool Near(const Rgb& a, const Rgb& b, float by) {
    return std::abs(a[0] - b[0]) < by && std::abs(a[1] - b[1]) < by && std::abs(a[2] - b[2]) < by;
}

void TestParts() {
    using tlc::DayPart;
    const tlc::DayHours hours;
    const auto at = [&](int h, int m) { return hours.PartAt(60 * h + m); };
    CHECK(at(4, 59) == DayPart::Night && at(5, 0) == DayPart::Morning);
    CHECK(at(11, 29) == DayPart::Morning && at(11, 30) == DayPart::Afternoon);
    CHECK(at(16, 59) == DayPart::Afternoon && at(17, 0) == DayPart::Evening);
    CHECK(at(18, 59) == DayPart::Evening && at(19, 0) == DayPart::Night);
    CHECK(at(0, 0) == DayPart::Night && at(23, 59) == DayPart::Night);
    // The clock of the console set back: only the hour counts, not where it came from.
    CHECK(at(19, 1) == DayPart::Night && at(18, 58) == DayPart::Evening && at(5, 1) == DayPart::Morning &&
          at(4, 58) == DayPart::Night);
    CHECK(!hours.PartAt(-1) && !hours.PartAt(24 * 60)); // a clock that cannot be read
}

void TestTable() {
    auto files = Files();
    const auto load = [&] { return tlc::Daylight::Load(catalog_test::ReaderOf(files)); };
    const auto day = load();
    CHECK(day && day->Hours() == tlc::DayHours{});
    if (!day)
        return;
    const auto noon = day->At(12), night = day->At(22), dusk = day->At(16.5f), dark = day->At(18);
    CHECK(noon.graded && !noon.night && night.night && night.shadow == 0.5f);
    CHECK(std::abs(noon.sun[0] - noon.sun[2]) < 1e-5f && night.sun[2] > 2 * night.sun[0]);
    for (std::size_t k = 0; k < 3; ++k) {
        CHECK(std::abs(dusk.sun[k] - (noon.sun[k] + dark.sun[k]) / 2) < 1e-4f); // half way between two keys
        CHECK(night.Flat({0.5f, 0.5f, 0.5f})[k] < noon.Flat({0.5f, 0.5f, 0.5f})[k]);
    }
    CHECK(Near(day->At(24).sun, day->At(0).sun, 1e-6f) && Near(day->At(23.99f).sun, day->At(0).sun, 0.01f));
    CHECK(std::isfinite(day->At(std::nanf("")).sun[0]) && std::isfinite(day->At(-1e9f).sun[0]));
    CHECK(day->Of(tlc::DayPart::Night).sun == day->At(tlc::Daylight::NightHour).sun);
    // The evening: the table's, made pinker and its haze purple, the sea darker, the street lamps on.
    const auto table = day->At(tlc::Daylight::EveningHour), evening = day->Of(tlc::DayPart::Evening);
    CHECK(!table.night && evening.night && evening.shadow == table.shadow && evening.curve == table.curve);
    CHECK(evening.sun[0] > table.sun[0] && evening.sun[1] < table.sun[1] && evening.sun[2] < table.sun[2]);
    CHECK(evening.haze[1] < table.haze[1] && evening.haze[2] > table.haze[2]);
    for (std::size_t k = 0; k < 3; ++k) {
        CHECK(evening.water[k] < table.water[k]);
        CHECK(std::abs(evening.front[k] * table.sun[k] - table.front[k] * evening.sun[k]) < 1e-4f); // as the sun
    }
    // Straight curves change nothing but the brightness. The sea: its own colour at the hour it was measured.
    // At night the sea is bluer and less green than the light alone makes it, as on the capture.
    for (const Rgb& sea : {Rgb{0.1f, 0.5f, 0.6f}, Rgb{0.05f, 0.25f, 0.4f}}) {
        const auto fitted = day->Of(tlc::DayPart::Night).Sea(sea), plain = day->At(tlc::Daylight::NightHour).Sea(sea);
        CHECK(fitted[1] < plain[1] && fitted[2] > plain[2] && fitted[0] < plain[0]);
    }
    const auto seen = noon.Seen({0.2f, 0.4f, 0.1f});
    CHECK(std::abs(seen[0] / seen[1] - 0.5f) < 0.01f && std::abs(seen[2] / seen[1] - 0.25f) < 0.01f);
    const Rgb sea{0.1f, 0.5f, 0.6f};
    CHECK(Near(day->Of(tlc::DayPart::Morning).Sea(sea), sea, 0.01f) && night.Sea(sea)[1] < 0.8f * sea[1]);

    // Anything missing or damaged: no table, and the caller keeps the plain light.
    for (const auto& [name, bytes] : Files()) {
        files = Files();
        files.erase(name);
        CHECK(!load());
        for (std::size_t n = 0; n < bytes.size(); n += 7) {
            files[name] = Bytes(bytes.begin(), bytes.begin() + std::ptrdiff_t(n));
            CHECK(!load());
        }
        for (std::size_t i = 0; i < bytes.size(); ++i) { // whatever it says, no fault and no wild number
            files[name] = bytes;
            files[name][i] ^= 0xFF;
            if (const auto odd = load())
                for (const auto part : {tlc::DayPart::Evening, tlc::DayPart::Night})
                    for (const float v : odd->Of(part).Flat({1, 1, 1}))
                        CHECK(v >= 0 && v <= 1);
        }
    }
    files = Files();
    for (const char* field : {"LightColor", "LightIntensity", "SkyColor", "ExposureExp", "ShadowIntensity", "FogColor",
                              "ColorGradingG", "Hour"}) {
        files[Env] = Table(3, field);
        CHECK(!load());
    }
    // A slope that is a number, but whose products are not: refused, rather than a map of no colour.
    std::vector<Value> steep;
    for (int i = 0; i < 8; ++i)
        steep.push_back(Key(i, "", 3e38f));
    files[Env] = Write(Dict({{"SkyEnv", List(steep)}}));
    CHECK(!load());
    files[Env] = Table(3, "IrradianceIntensity"); // the game leaves this one out at two keys
    CHECK(load());
    files[Range("Night")] = Write(Dict({{"BeginTime", Dict({{"Hour", I32(4)}})}})); // before the morning
    CHECK(!load());
    files = Files();
    files[Range("Evening")] = Write(Dict({{"BeginTime", Dict({{"Hour", I32(19)}})}})); // not before the night
    CHECK(!load());
}

void TestMaterials() {
    using catalog_test::Zstd;
    std::map<std::string, Bytes> files = Files();
    const auto model = [&](const char* name, bfres_test::Material material) {
        auto p = bfres_test::TwoBones(1);
        p.shapes.resize(1);
        p.materials = {std::move(material)};
        files[std::string("Model/") + name + ".bfres.zs"] = Zstd(bfres_test::Writer{}.Write({{name, p}}));
    };
    const std::vector<std::pair<const char*, std::vector<float>>> power{
        {"emission_intensity", {2}}, {"night_emission_intensity", {5}}, {"emission_color", {1, 0.5f, 0}}};
    model("Lamp", {"mt", {{"_e0", "Lamp_Emm"}}, {}, 0.25f, {{"enable_emission", true}, {"enable_emission_map", true},
                   {"enable_emission_with_switch", true}}, {{"texcoord_select_emmmap", "1"}}, power});
    model("Sign", {"mt", {{"_e0", "Lamp_Emm"}}, {}, 0.25f, {{"enable_night_emission", true}, {"enable_emission", true},
                   {"enable_emission_map", true}}, {}, power});
    model("Home", {"mt_WindowLight", {{"_e0", "Lamp_Emm"}}, {}, 0.25f, {{"enable_emission", true},
                   {"enable_emission_map", true}}, {}, power});
    model("Leaf", {"mt", {}, {}, 0.25f, {{"enable_transmission", true}}, {},
                   {{"transmission_color_backlight", {0, 1, 0}}, {"transmission_rate", {0.5f}}}});
    model("Glass", {"mt", {}, {{"gsys_render_state_mode", "translucent"}}});
    files["Tex/Lamp_Emm.bntx.zs"] =
        Zstd(OneTexture(0x1A06, 4, 4, 0, SwizzleCells({0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0}, 8, 1, 0)));
    const auto read = catalog_test::ReaderOf(files);
    const auto day = tlc::Daylight::Load(read);
    CHECK(day.has_value());
    if (!day)
        return;
    tlc::ModelStore plain(read, {}), noon(read, {}, 128, day->At(12)), night(read, {}, 128, day->At(22));
    const auto paint = [](tlc::ModelStore& store, const char* name) {
        const auto* parts = store.Get({name, name});
        CHECK(parts && parts->size() == 1);
        return parts && !parts->empty() ? parts->front().paint : tlc::Paint{};
    };
    for (const char* name : {"Lamp", "Sign", "Home", "Leaf", "Glass"}) { // the map as it was: none of it
        const auto p = paint(plain, name);
        CHECK(!p.glow && !p.light && p.through == Rgb{});
    }
    CHECK(!paint(noon, "Lamp").glow); // lit by the game's switch, at night
    const auto lamp = paint(night, "Lamp");
    const float unit = day->At(22).emission;
    CHECK(lamp.glow && Near(lamp.glow_color, {2 * unit, unit, 0}, 1e-5f));
    CHECK(Near(paint(noon, "Sign").glow_color, {2 * unit, unit, 0}, 1e-5f) &&
          Near(paint(night, "Sign").glow_color, {5 * unit, 2.5f * unit, 0}, 1e-5f));
    CHECK(!paint(night, "Home").glow && !paint(noon, "Home").glow); // it would say that someone is in
    const auto leaf = paint(noon, "Leaf");
    CHECK(leaf.through[0] == 0 && leaf.through[1] > 0 && leaf.through[2] == 0);
    CHECK(paint(noon, "Glass").light && paint(night, "Glass").light);
}

// What is drawn keeps its own light beside its colour, and a glass over it takes the light of the hour.
void TestBand() {
    const auto files = Files();
    const auto day = tlc::Daylight::Load(catalog_test::ReaderOf(files));
    CHECK(day.has_value());
    if (!day)
        return;
    const auto night = day->At(22);
    const tlc::Rgba white{1, 1, false, {255, 255, 255, 255}}, veil{1, 1, false, {255, 255, 255, 128}};
    const auto square = raster_test::Square(0, 0, 4, 4, 0);
    auto floor = raster_test::Of(square);
    floor.paint.glow = &white;
    floor.paint.glow_color = {0.5f, 0.25f, 0};
    floor.paint.through = {0, 0.125f, 0};
    tlc::Band with, without;
    with.Reset(8, 0, 8, -1, true);
    without.Reset(8, 0, 8, -1);
    CHECK(tlc::Raster::Solid(floor, {2, 0, 0}, with) == 64 && tlc::Raster::Solid(floor, {2, 0, 0}, without) == 64);
    CHECK(without.glow.empty() && without.through.empty() && with.glow.size() == 64);
    CHECK(with.glow[9].r == 0.5f && with.glow[9].g == 0.25f && with.through[9].g == 0.125f);
    CHECK(with.color[9].r == without.color[9].r && with.depth == without.depth);
    // Something plain drawn above covers its light too.
    const auto above = raster_test::Square(0, 0, 4, 4, 1);
    with.Reset(8, 0, 8, -1, true);
    tlc::Raster::Solid(floor, {2, 0, 0}, with);
    tlc::Raster::Solid(raster_test::Of(above, 2), {2, 0, 0}, with);
    bool covered = false;
    for (std::size_t i = 0; i < with.id.size(); ++i)
        if (with.id[i] == 2) {
            covered = true;
            CHECK(with.glow[i].r == 0 && with.through[i].g == 0);
        }
    CHECK(covered);

    auto glass = raster_test::Of(above);
    glass.paint.texture = &veil;
    const auto blended = [&](const tlc::Light* light) {
        tlc::Band band;
        band.Reset(8, 0, 8, -1);
        band.color.assign(band.color.size(), {0, 0, 0});
        glass.paint.light = light;
        tlc::Raster::Blend(glass, {2, 0, 0}, band);
        return band.color[9].r;
    };
    const float bare = blended(nullptr), lit = blended(&night);
    CHECK(std::abs(bare - 128 / 255.f) < 1e-4f && std::abs(lit - bare * night.Flat({1, 1, 1})[0]) < 1e-4f && lit < bare);
}

// The figures' light, and the loading icon's petals (Common_LoadingIcon_00 Loop).
void TestFigureLightAndIcon() {
    const auto noon = tlc::living::TintOf(tlc::DayPart::Afternoon), night = tlc::living::TintOf(tlc::DayPart::Night);
    CHECK(noon == (std::array<float, 3>{1, 1, 1}) && tlc::living::TintOf(std::nullopt) == noon);
    CHECK(night[0] < night[1] && night[1] < night[2] && night[0] > 0.15f); // blue, and a face can still be read
    using tlc::loading::Petal;
    CHECK(Petal(0, 8) == 0 && Petal(0, 18) == 235 && Petal(0, 28) == 0 && Petal(0, 33) == 0 && Petal(0, 48) == 235);
    for (int petal = 1; petal < 8; ++petal)
        for (int f = 0; f < 58; ++f)
            CHECK(Petal(petal, f) == Petal(petal - 1, f + 4)); // 4 frames before the last one
}

} // namespace light_test

void TestLight() {
    light_test::TestParts();
    light_test::TestTable();
    light_test::TestMaterials();
    light_test::TestBand();
    light_test::TestFigureLightAndIcon();
}
