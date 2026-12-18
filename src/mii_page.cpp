// SPDX-License-Identifier: GPL-3.0-or-later
#include "mii_page.h"

#include <algorithm>
#include <utility>

namespace tlc {
namespace {

constexpr const char* Prefix = "module:tlc:editor:";

// Where each setting is in CharInfoEx, 0: none; in the order of Steps.
constexpr std::array<std::uint8_t, mii::PadRows> Where(mii::Part part) {
    switch (part) {
    case mii::Part::Brows: return {122, 121, 120, 118, 119};
    case mii::Part::Eyes: return {84, 83, 82, 80, 81};
    case mii::Part::Nose: return {125, 0, 0, 124, 0};
    case mii::Part::Mouth: return {131, 0, 130, 128, 129};
    case mii::Part::Ears: return {77, 0, 0, 76, 0};
    case mii::Part::Glasses: return {145, 0, 0, 143, 144};
    default: return {};
    }
}

std::uint32_t Mixed(std::uint32_t sum, std::uint32_t v) { return (sum ^ v) * 16777619u; }

} // namespace

Steps StepsOf(mii::Part part, const live::Face& first, const live::Face& now) {
    Steps out;
    const auto where = Where(part);
    for (std::size_t i = 0; i < out.size(); ++i)
        if (where[i])
            out[i] = (int(now[where[i]]) - int(first[where[i]])) * (i ? 1 : -1); // the height counts down from the top
    return out;
}

void MiiPage::Live(const std::optional<live::Editing>& now) {
    std::scoped_lock lock{mutex_};
    if (!now)
        return;
    if (!now->open) {
        first_.reset(), face_.reset();
        return;
    }
    if (!first_ || !std::equal(first_->begin(), first_->begin() + 16, now->face.begin())) // another Mii: its own number
        first_ = now->face;
    face_ = now->face;
}

void MiiPage::Look(const std::uint8_t* frame, std::uint64_t, std::int64_t) {
    sight_ = mii::SightOf(ScreenView{frame, 1});
    if (sight_.mode == mii::Mode::None)
        return;
    last_ = sight_;
    if (sight_.part)
        part_ = sight_.part;
}

void MiiPage::Publish(PageTick& tick) {
    looking_ = tick.shown;
    // The make-up is drawn on another screen, and one comes back. Anywhere else the Mii is finished, or left.
    if (tick.context.screen != Screen::MiiEditor && tick.context.screen != Screen::Drawing && !tick.shown)
        last_ = {}, part_.reset();

    const auto tag = tick.Tag();
    const bool parts = part_ && (last_.mode == mii::Mode::Face || last_.mode == mii::Mode::Palette);
    opening_.clear();
    loaded_ = true;
    if (last_.mode != mii::Mode::None) {
        std::uint32_t sum = 2166136261u;
        {
            std::scoped_lock lock{mutex_};
            for (const auto& p : people_)
                sum = Mixed(Mixed(sum, std::uint32_t(tick.FaceKey(p.slot))), p.slot * 16 + p.type);
        }
        std::string key = std::string(Prefix) + "types:" + std::to_string(sum) + ":";
        for (const auto& v : last_.nature)
            key += char('0' + v.value_or(0));
        key += tag;
        if (shown_side_.empty() || tick.Here(key))
            shown_side_ = key;
        else if (key != shown_side_) // the old picture stays until the new one has come
            tick.Text("editor.a0", key);
        opening_.push_back(key);
        loaded_ &= tick.Here(key);
        tick.Text("editor.side", shown_side_);
    }
    for (std::size_t i = 0; parts && i < mii::Parts; ++i) {
        const auto key = std::string(Prefix) + "part:" + std::to_string(i) + ":" + (part_ == i ? "1" : "0") + tag;
        tick.Text(("editor.t" + std::to_string(i)).c_str(), key);
        opening_.push_back(key);
        loaded_ &= tick.Here(key);
    }
    std::string steps;
    if (parts) {
        std::scoped_lock lock{mutex_};
        if (first_ && face_)
            for (const auto& s : StepsOf(mii::Part(*part_), *first_, *face_))
                steps += (s ? std::to_string(*s) : "x") + ",";
    }
    const bool any = steps.find_first_of("0123456789") != std::string::npos;
    if (any) {
        const auto key = std::string(Prefix) + "steps:" + steps + tag;
        if (shown_steps_.empty() || tick.Here(key))
            shown_steps_ = key;
        else if (key != shown_steps_)
            tick.Text("editor.a1", key);
        tick.Text("editor.steps", shown_steps_);
    } else {
        shown_steps_.clear();
    }
    tick.I64("editor.has_steps", any);
    tick.I64("editor.has_side", last_.mode != mii::Mode::None);
    tick.I64("editor.parts", parts);
}

void MiiPage::Save(const PageSave& save) {
    std::vector<Person> people;
    if (save.island.residents)
        for (const auto& r : *save.island.residents)
            if (r.personality)
                people.push_back({r.slot, *r.personality});
    std::scoped_lock lock{mutex_};
    people_ = std::move(people);
}

} // namespace tlc
