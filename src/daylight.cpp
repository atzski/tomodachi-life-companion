// SPDX-License-Identifier: GPL-3.0-or-later
#include "daylight.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "byml.h"

namespace tlc {
namespace {

constexpr std::size_t MaxPoints = 64; // of a colour curve; the game's have 2 to 5

// From the game's units to the map's. Not in its files: fitted together on 18 surfaces of three captures of
// known hour, floors and objects with the same weight (docs/ASSETS.md).
constexpr float SunScale = 0.1767f, SkyScale = 0.0746f, HazeScale = 0.1051f, FrontShare = 0.1516f;
// What leaves a lit matt surface is its light over pi; what a material emits is not divided.
constexpr float EmissionScale = SunScale * std::numbers::pi_v<float>;
// The sea of the night, by channel, over what the light alone gives (too green, not blue enough): fitted on seven
// tints of the capture of 22:19, from the shore to the open sea (mean error 18 before, 3 after).
constexpr Light::Rgb NightSea{0.66f, 0.67f, 1.125f};
// The evening, by channel, over what the table gives: the capture of 18:28 is pinker, its haze purple rather than
// orange. Fitted on the same 18 surfaces of that one capture (docs/ASSETS.md); why the game differs is not known.
constexpr Light::Rgb EveningLight{1.28f, 0.69f, 0.66f}, EveningHaze{0.43f, 0.50f, 3.08f};
constexpr Light::Rgb EveningSea{0.56f, 0.42f, 0.66f};
// How much a flat floor faces the sun, from the direction of the map's shadows (1, 0.9, 1).
constexpr float FlatSun = 0.5965f;

float Encode(float v) { // linear to sRGB, IEC 61966-2-1
    v = std::clamp(v, 0.f, 1.f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
}
float Decode(float v) {
    v = std::clamp(v, 0.f, 1.f);
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

float Luminance(const Light::Rgb& c) {
    return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
}

float Read(const std::vector<float>& table, std::size_t channel, float linear) {
    const float at = std::sqrt(std::clamp(linear, 0.f, 1.f)) * Light::Steps;
    const int i = std::min(int(at), Light::Steps - 1);
    const float* v = table.data() + channel * std::size_t(Light::Steps + 1) + std::size_t(i);
    return v[0] + (v[1] - v[0]) * (at - float(i));
}

std::optional<float> Finite(const Byml::Node& row, std::string_view key) {
    const auto v = row.Get(key).Float();
    return v && std::isfinite(*v) && std::abs(*v) < 1e4f ? v : std::nullopt;
}

std::optional<Light::Rgb> Colour(const Byml::Node& row, std::string_view key) {
    const auto c = row.Get(key);
    const auto r = Finite(c, "R"), g = Finite(c, "G"), b = Finite(c, "B");
    return r && g && b ? std::optional{Light::Rgb{*r, *g, *b}} : std::nullopt;
}

// Minutes of the day of "BeginTime". The file leaves the minutes out when they are 0: then the hour is the only
// field. An hour that cannot be read is never taken as 0.
std::optional<int> Minutes(const FileReader& read, const char* range) {
    const auto bytes = read(std::string("Parameter/ClockSystem/") + range + ".game__TimeRangeParam.bgyml");
    const auto doc = bytes ? Byml::Parse(*bytes) : std::nullopt;
    if (!doc)
        return std::nullopt;
    const auto root = doc->Root();
    const auto time = root.Get("BeginTime");
    const auto h = time.Get("Hour").Integer();
    const auto m = time.Size() == 1 ? std::optional<std::int64_t>{0} : time.Get("Minute").Integer();
    if (!h || !m || *h < 0 || *h > 23 || *m < 0 || *m > 59)
        return std::nullopt;
    return int(*h * 60 + *m);
}

} // namespace

Light::Rgb Light::Seen(const Rgb& x) const {
    Rgb out;
    if (!graded) {
        for (std::size_t k = 0; k < 3; ++k)
            out[k] = 1 - std::exp(-x[k]);
        return out;
    }
    // The brightness is bent, not each channel: one by one, bright greens and oranges turn yellow.
    const float m = Luminance(x), bend = m > 1e-6f ? (1 - std::exp(-m)) / m : 1;
    for (std::size_t k = 0; k < 3; ++k)
        out[k] = Read(curve, k, x[k] * bend);
    return out;
}

Light::Rgb Light::Flat(const Rgb& albedo) const {
    Rgb x;
    for (std::size_t k = 0; k < 3; ++k)
        x[k] = albedo[k] * (sky[k] + sun[k] * FlatSun) + haze[k];
    return Seen(x);
}

// The haze is left out: the game fades its water by the depth instead, and the captures agree.
Light::Rgb Light::Sea(const Rgb& measured) const {
    Rgb x;
    for (std::size_t k = 0; k < 3; ++k)
        x[k] = Read(back, k, measured[k]);
    const float m = std::min(Luminance(x), 0.999f), bend = m > 1e-6f ? -std::log(1 - m) / m : 1;
    for (std::size_t k = 0; k < 3; ++k)
        x[k] *= bend * water[k];
    return Seen(x);
}

std::optional<DayPart> DayHours::PartAt(int minute) const {
    if (minute < 0 || minute >= 24 * 60)
        return std::nullopt;
    if (minute < morning || minute >= night)
        return DayPart::Night;
    return minute < afternoon ? DayPart::Morning : minute < evening ? DayPart::Afternoon : DayPart::Evening;
}

std::optional<Daylight> Daylight::Load(const FileReader& read) {
    Daylight out;
    const auto morning = Minutes(read, "EarlyMorning"), noon = Minutes(read, "Afternoon"),
               evening = Minutes(read, "Evening"), night = Minutes(read, "Night");
    if (!morning || !noon || !evening || !night || *morning >= *noon || *noon >= *evening || *evening >= *night)
        return std::nullopt;
    out.hours_ = {*morning, *noon, *evening, *night};

    const auto bytes = read("Parameter/EnvSystem/System.gfx__EnvSystem.bgyml");
    const auto doc = bytes ? Byml::Parse(*bytes) : std::nullopt;
    if (!doc)
        return std::nullopt;
    const auto root = doc->Root();
    const auto rows = root.Get("SkyEnv");
    if (rows.Size() != out.keys_.size())
        return std::nullopt;
    for (std::size_t i = 0; i < out.keys_.size(); ++i) {
        const auto row = rows.At(i);
        Key& key = out.keys_[i];
        const auto hour = row.Get("Hour"); // left out when it is 0
        if (hour.Valid() ? hour.Integer() != std::int64_t(3 * i) : i != 0)
            return std::nullopt;
        const auto sun = Colour(row, "LightColor"), sky = Colour(row, "SkyColor"), fog = Colour(row, "FogColor");
        const auto sun_power = Finite(row, "LightIntensity"), sky_power = Finite(row, "SkyIntensity"),
                   exposure = Finite(row, "ExposureExp"), shadow = Finite(row, "ShadowIntensity");
        if (!sun || !sky || !fog || !sun_power || !sky_power || !exposure || !shadow || std::abs(*exposure) > 8)
            return std::nullopt;
        // Left out at 9:00 and 15:00: taken as 1, which is supposed, as the engine's default is not in the files.
        const bool dimmed = row.Get("IrradianceIntensity").Valid();
        const auto dim = dimmed ? Finite(row, "IrradianceIntensity") : std::optional{1.f};
        if (!dim)
            return std::nullopt;
        for (std::size_t k = 0; k < 3; ++k) {
            key.sun[k] = std::max(0.f, (*sun)[k] * *sun_power);
            key.sky[k] = std::max(0.f, (*sky)[k] * *sky_power * *dim);
            key.fog[k] = std::max(0.f, (*fog)[k]);
            const auto curve = row.Get(std::array{"ColorGradingR", "ColorGradingG", "ColorGradingB"}[k]);
            const auto data = curve.Get("Data");
            if (curve.Get("Type").String() != "Hermit2D" || curve.Get("MaxX").Float() != 1.f || data.Size() < 6 ||
                data.Size() % 3 != 0 || data.Size() > 3 * MaxPoints)
                return std::nullopt;
            for (std::size_t p = 0; p < data.Size(); p += 3) {
                std::array<float, 3> point{};
                for (std::size_t c = 0; c < 3; ++c) {
                    const auto v = data.At(p + c).Float();
                    if (!v || !std::isfinite(*v) || std::abs(*v) >= 1e4f) // as Finite: larger ones would not stay numbers
                        return std::nullopt;
                    point[c] = *v;
                }
                if (!key.curve[k].empty() && !(point[0] > key.curve[k].back()[0]))
                    return std::nullopt;
                key.curve[k].push_back(point);
            }
        }
        key.exposure = *exposure;
        key.shadow = std::clamp(*shadow, 0.f, 1.f);
    }
    return out;
}

namespace {
struct Between {
    std::size_t from, to;
    float part;
};
// The keys around an hour. That the game goes straight from one to the next is supposed; it fits the captures.
Between Around(float hour) {
    hour = std::isfinite(hour) ? std::fmod(std::fmod(hour, 24.f) + 24.f, 24.f) : 0.f;
    const auto from = std::min(std::size_t(hour / 3), std::size_t(7));
    return {from, (from + 1) % 8, hour / 3 - float(from)};
}
} // namespace

Daylight::Mixed Daylight::Mix(float hour) const {
    const auto [from, to, part] = Around(hour);
    const Key &a = keys_[from], &b = keys_[to];
    const auto mix = [part = part](float x, float y) { return x + (y - x) * part; };
    Mixed out;
    out.power = std::exp2(mix(a.exposure, b.exposure));
    out.shadow = mix(a.shadow, b.shadow);
    for (std::size_t k = 0; k < 3; ++k) {
        out.sun[k] = SunScale * out.power * mix(a.sun[k], b.sun[k]);
        out.sky[k] = SkyScale * out.power * mix(a.sky[k], b.sky[k]);
        out.haze[k] = HazeScale * out.power * mix(a.fog[k], b.fog[k]);
    }
    return out;
}

float Daylight::Curve(float hour, std::size_t channel, float x) const {
    const auto [from, to, part] = Around(hour);
    const auto value = [&](const Key& key) {
        const auto& points = key.curve[channel];
        std::size_t i = 0;
        while (i + 2 < points.size() && x >= points[i + 1][0])
            ++i;
        const auto &p = points[i], &q = points[i + 1];
        const float wide = q[0] - p[0], t = std::clamp((x - p[0]) / wide, 0.f, 1.f), t2 = t * t, t3 = t2 * t;
        return (2 * t3 - 3 * t2 + 1) * p[1] + (t3 - 2 * t2 + t) * p[2] * wide + (3 * t2 - 2 * t3) * q[1] +
               (t3 - t2) * q[2] * wide;
    };
    const float a = value(keys_[from]);
    return std::clamp(a + (value(keys_[to]) - a) * part, 0.f, 1.f);
}

Light Daylight::At(float hour) const {
    const auto now = Mix(hour), then = Mix(MorningHour);
    Light out;
    out.sun = now.sun;
    out.sky = now.sky;
    out.haze = now.haze;
    out.shadow = now.shadow;
    out.graded = true;
    // What the game turns on "at night" (AutoNightOn): its hour is supposed to be the clock's.
    const int minute = int(Around(hour).from) * 180 + int(Around(hour).part * 180);
    out.night = hours_.PartAt(std::min(minute, 24 * 60 - 1)) == DayPart::Night;
    out.emission = EmissionScale * now.power;
    for (std::size_t k = 0; k < 3; ++k) {
        out.front[k] = FrontShare * now.sun[k];
        out.water[k] = (now.sky[k] + now.sun[k] * FlatSun) / std::max(then.sky[k] + then.sun[k] * FlatSun, 1e-3f);
    }
    constexpr std::size_t Wide = Light::Steps + 1;
    out.curve.resize(3 * Wide);
    out.back.resize(3 * Wide);
    for (std::size_t k = 0; k < 3; ++k) {
        std::vector<float> seen(Wide); // of the morning, never going down
        for (std::size_t i = 0; i < Wide; ++i) {
            const float root = float(i) / Light::Steps;
            out.curve[k * Wide + i] = Decode(Curve(hour, k, Encode(root * root)));
            seen[i] = std::max(i ? seen[i - 1] : 0.f, Decode(Curve(MorningHour, k, Encode(root * root))));
        }
        std::size_t at = 0;
        for (std::size_t i = 0; i < Wide; ++i) {
            const float root = float(i) / Light::Steps, want = root * root;
            while (at + 2 < Wide && seen[at + 1] < want)
                ++at;
            const float rise = seen[at + 1] - seen[at],
                        step = rise > 0 ? std::clamp((want - seen[at]) / rise, 0.f, 1.f) : 0.f;
            const float given = (float(at) + step) / Light::Steps;
            out.back[k * Wide + i] = given * given;
        }
    }
    return out;
}

Light Daylight::Of(DayPart part) const {
    switch (part) {
    case DayPart::Morning:
        return At(MorningHour);
    case DayPart::Afternoon:
        return At(AfternoonHour);
    case DayPart::Evening: {
        auto out = At(EveningHour);
        out.night = true; // the street lamps are already on in the capture
        for (std::size_t k = 0; k < 3; ++k) {
            out.sun[k] *= EveningLight[k];
            out.sky[k] *= EveningLight[k];
            out.front[k] *= EveningLight[k];
            out.haze[k] *= EveningHaze[k];
            out.water[k] *= EveningSea[k];
        }
        return out;
    }
    case DayPart::Night:
        break;
    }
    auto out = At(NightHour);
    for (std::size_t k = 0; k < 3; ++k)
        out.water[k] *= NightSea[k];
    return out;
}

} // namespace tlc
