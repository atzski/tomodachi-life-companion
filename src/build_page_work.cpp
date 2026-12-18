// SPDX-License-Identifier: GPL-3.0-or-later
// The building page on the workers: the save, the tables, the names read in the game's picture, the pictures.
#include "build_page.h"

#include <algorithm>
#include <charconv>
#include <utility>

#include "island.h"
#include "profile.h" // ShownName

namespace tlc {
namespace {

// The numbers of a key, separated by ':'.
std::optional<std::vector<std::int64_t>> Numbers(std::string_view text, std::size_t count) {
    std::vector<std::int64_t> out;
    while (!text.empty()) {
        std::int64_t v = 0;
        const auto end = std::min(text.find(':'), text.size());
        const auto r = std::from_chars(text.data(), text.data() + end, v);
        if (r.ec != std::errc{} || r.ptr != text.data() + end)
            return std::nullopt;
        out.push_back(v);
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    return out.size() == count ? std::optional{std::move(out)} : std::nullopt;
}

} // namespace

void BuildPage::Save(const PageSave& save) {
    auto raw = std::make_shared<Raw>();
    raw->generation = save.generation;
    auto stock = ReadInventory(save.player, InventoryShelf::MapObject);
    possible_ = stock.has_value();
    if (stock)
        raw->objects = std::move(*stock);
    std::scoped_lock lock{mutex_};
    raw_ = std::move(raw);
}

void BuildPage::Owned(const SaveContainer* player, bool) {
    auto stock = player ? ReadInventory(*player, InventoryShelf::MapObject) : std::nullopt;
    std::scoped_lock lock{mutex_};
    if (!stock || !raw_)
        return;
    const auto alike = [](const StockEntry& a, const StockEntry& b) { return a.key == b.key && a.count == b.count && a.state == b.state; };
    if (!std::ranges::equal(*stock, raw_->objects, alike))
        raw_ = std::make_shared<Raw>(Raw{raw_->generation, raw_->version + 1, std::move(*stock)});
}

std::shared_ptr<const BuildPage::Ready> BuildPage::Prepare(const PageDraw& draw, const Raw& raw) {
    const auto tables = draw.Tables();
    if (!tables)
        return nullptr;
    if (!data_) {
        auto data = BuildData::Load(draw.Rom(), *tables);
        if (!data)
            return nullptr;
        data_ = std::make_shared<const BuildData>(std::move(*data));
    }
    if (!names_ || names_in_ != draw.Language()) {
        std::vector<std::string> names, numbers;
        name_keys_.clear();
        for (const auto& item : tables->Items())
            if (item.shelf == Shelf::MapObject && !item.parent && item.name && data_->places.contains(item.hash))
                if (auto name = ShownName(*item.name))
                    names.push_back(std::move(*name)), name_keys_.push_back(item.hash);
        for (int i = 0; i <= 999; ++i)
            numbers.push_back(std::to_string(i));
        names_ = std::make_unique<EditNames>(std::move(names));
        numbers_ = std::make_unique<EditNames>(std::move(numbers));
        names_in_ = draw.Language();
    }
    auto out = std::make_shared<Ready>();
    out->generation = raw.generation, out->version = raw.version;
    for (const auto key : name_keys_) {
        const auto& place = data_->places.at(key);
        out->things.push_back({{key, place.shelf, place.sort, false, 0}, 0});
    }
    for (const auto& e : raw.objects) {
        const auto* item = tables->Find(Shelf::MapObject, e.key);
        const auto base = item ? item->parent.value_or(e.key) : 0;
        const auto at = std::ranges::find(out->things, base, [](const Thing& t) { return t.drawer.key; });
        const int count = std::max(0, e.count.value_or(0));
        if (!item || at == out->things.end() || (count == 0 && e.state != ItemState::Opened && e.state != ItemState::Obtained))
            continue;
        at->drawer.listed = true;
        ++at->drawer.colours;
        at->count += count;
    }
    std::ranges::stable_sort(out->things, {}, [](const Thing& t) { return std::pair{t.drawer.shelf, t.drawer.sort}; });
    return out;
}

std::optional<Picture> BuildPage::Draw(const PageDraw& draw, const std::string& rest) {
    const auto colon = std::min(rest.find(':'), rest.size());
    const auto word = std::string_view{rest}.substr(0, colon);
    const auto tail = std::string_view{rest}.substr(std::min(colon + 1, rest.size()));
    const auto nothing = [] { return Picture{2, 2, std::vector<std::uint8_t>(16)}; };
    if (word == "clear")
        return nothing();
    if (word == "base") {
        std::shared_ptr<const Raw> raw;
        {
            std::scoped_lock lock{mutex_};
            raw = raw_;
        }
        auto ready = raw ? Prepare(draw, *raw) : nullptr;
        if (!ready)
            return std::nullopt;
        std::scoped_lock lock{mutex_};
        prepared_ = std::move(ready);
        return nothing();
    }
    if (word == "read") {
        std::optional<Asked> asked;
        {
            std::scoped_lock lock{mutex_};
            asked = asked_;
        }
        const auto n = Numbers(tail, 1);
        if (!n || !names_ || !asked || asked->number != n->front())
            return nothing(); // of the past
        Read read;
        if (const auto i = names_->Read(draw.Art(), asked->label, asked->hand ? EditText::Hand : EditText::Balloon))
            read.key = name_keys_[*i];
        if (asked->count)
            if (const auto i = numbers_->Read(draw.Art(), *asked->count, EditText::Number))
                read.count = int(*i);
        std::scoped_lock lock{mutex_};
        answers_.emplace_back(asked->written, read);
        if (asked_ && asked_->number == asked->number)
            asked_.reset();
        return nothing();
    }
    const auto words = draw.Words();
    static const Messages None;
    const BuildArt art{draw.Art(), words ? *words : None, draw.Icons(), draw.Rom(), draw.Astc(), cache_};
    const auto icon = [&](std::string_view hex) -> std::string {
        std::uint32_t key = 0;
        const auto r = std::from_chars(hex.data(), hex.data() + hex.size(), key, 16);
        const auto tables = draw.Tables();
        const auto* item = tables && r.ec == std::errc{} && r.ptr == hex.data() + hex.size() ? tables->Find(Shelf::MapObject, key) : nullptr;
        return item ? IconPath(*item).value_or("") : "";
    };
    if (word == "card" || word == "pad") { // the thing (hexadecimal) : its number : the look; or : the dropper
        const auto n = tail.size() > 9 && tail[8] == ':' ? Numbers(tail.substr(9), 2) : std::nullopt;
        if (!n || (*n)[1] < 0 || (*n)[1] > 2)
            return std::nullopt;
        if (word == "card")
            return art.Card(icon(tail.substr(0, 8)), int((*n)[0]), BuildArt::Look((*n)[1]));
        return art.Pad(icon(tail.substr(0, 8)), (*n)[0] >= 0 ? std::optional{int((*n)[0])} : std::nullopt, (*n)[1] != 0);
    }
    if (word == "shelf") {
        const auto n = Numbers(tail, 2);
        return n && (*n)[0] >= 0 && (*n)[0] < std::int64_t(Shelves) ? art.Shelf(std::size_t((*n)[0]), (*n)[1] != 0) : std::nullopt;
    }
    if (word == "plate") {
        const auto n = Numbers(tail, 2);
        if (!n || (*n)[0] < 0 || (*n)[0] >= int(BuildTool::Count) || (*n)[1] < 0 || (*n)[1] > 2)
            return std::nullopt;
        const auto tool = BuildTool((*n)[0]);
        const bool half = tool == BuildTool::TurnLeft || tool == BuildTool::TurnRight;
        return art.Plate(tool, BuildArt::Look((*n)[1]), half ? 166 : 344, tool == BuildTool::Place ? 226 : half ? 156 : 132);
    }
    if (word == "pill") { // tool * 4 + look, side by side
        for (const std::size_t count : {1, 2})
            if (const auto n = Numbers(tail, count)) {
                std::vector<std::pair<BuildTool, BuildArt::Look>> tools;
                for (const auto v : *n) {
                    if (v < 0 || v / 4 >= int(BuildTool::Count) || v % 4 > 2)
                        return std::nullopt;
                    tools.emplace_back(BuildTool(v / 4), BuildArt::Look(v % 4));
                }
                return art.Pill(tools);
            }
        return std::nullopt;
    }
    if (word == "knob")
        return art.Knob();
    if (word == "where")
        return art.Where();
    return word == "next" ? art.Arrow(false) : word == "prev" ? art.Arrow(true) : std::nullopt;
}

} // namespace tlc
