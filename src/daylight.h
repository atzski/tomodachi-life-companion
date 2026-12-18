// SPDX-License-Identifier: GPL-3.0-or-later
// The light the game has at an hour, read from its own tables (Parameter/EnvSystem, Parameter/ClockSystem)
// in the player's game. Slow to load: never from sample or tick. No Eden dependency.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "game_files.h"

namespace tlc {

// The light of a map. A plain Light is the one the map always had: fitted on a capture of the game, not read
// from its files, seen = 1 - exp(-(albedo * light + haze)) (docs/ASSETS.md).
struct Light {
    using Rgb = std::array<float, 3>; // linear
    Rgb sun{3.35f, 3.35f, 3.35f}, sky{0.95f, 1.0f, 1.3f}, haze{0.087f, 0.122f, 0.160f};
    // What walls that face the south get more than the sky gives, by the walls of the coast.
    Rgb front{0.9f, 0.9f, 0.9f};
    float shadow = 1; // part of the sun that a shadow takes away

    // True: from the game's tables. Only then do the materials' own lights, the glasses, the sea and the colour
    // curves follow the hour.
    bool graded = false;
    bool night = false;      // the lights the game turns on at night are on
    float emission = 0;      // light of a material whose emission is 1
    Rgb water{1, 1, 1};      // light on the sea, for the one it had when its colours were measured
    // Steps + 1 values per channel: linear colour out, for the square root of the one that went in. `back`: from
    // what is seen when the sea was measured to what the light gave.
    static constexpr int Steps = 1024;
    std::vector<float> curve, back;

    // What is seen of the light that comes from a place (`haze` included).
    Rgb Seen(const Rgb& light) const;
    // A flat thing in full sun; `graded` only.
    Rgb Flat(const Rgb& albedo) const;
    // The sea, from a colour measured at MorningHour; `graded` only.
    Rgb Sea(const Rgb& measured) const;
};

// The four lights that captures of the game confirm.
enum class DayPart : std::uint8_t { Morning, Afternoon, Evening, Night };

// When each begins, in minutes of the day, as the game's clock has it.
struct DayHours {
    int morning = 5 * 60, afternoon = 11 * 60 + 30, evening = 17 * 60, night = 19 * 60;
    // `minute`: of the local day. Outside 0 to 1439: nullopt, and the caller keeps the light it has.
    std::optional<DayPart> PartAt(int minute) const;
    bool operator==(const DayHours&) const = default;
};

using FileReader = std::function<std::optional<ByteVector>(const std::string& path)>; // a CatalogReader

class Daylight {
public:
    // Hours of the captures of the game that the scales were fitted on.
    static constexpr float MorningHour = 7 + 37 / 60.f, AfternoonHour = 14 + 16 / 60.f,
                           EveningHour = 18 + 28 / 60.f, NightHour = 22 + 19 / 60.f;

    // nullopt: a table is missing, damaged or of another shape. The map then keeps the plain Light.
    static std::optional<Daylight> Load(const FileReader& read);

    const DayHours& Hours() const { return hours_; }
    // The light of the game's table at an hour, 0 to 24, between two of its eight keys.
    Light At(float hour) const;
    // The light of a part of the day: the table's at the hour of its capture, with what that capture corrects.
    Light Of(DayPart part) const;

private:
    struct Key {
        Light::Rgb sun{}, sky{}, fog{}; // colour times intensity
        float exposure = 0, shadow = 0;
        std::array<std::vector<std::array<float, 3>>, 3> curve; // x, y, slope
    };
    struct Mixed {
        Light::Rgb sun{}, sky{}, haze{};
        float power = 1, shadow = 1; // power: 2 ^ exposure, already in the three colours
    };
    Mixed Mix(float hour) const;
    // The colour curve of a channel at an hour, sRGB 0 to 1 to sRGB 0 to 1.
    float Curve(float hour, std::size_t channel, float x) const;

    DayHours hours_;
    std::array<Key, 8> keys_; // one every 3 hours
};

} // namespace tlc
