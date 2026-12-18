// SPDX-License-Identifier: GPL-3.0-or-later
#include "witness.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <system_error>

namespace tlc {
namespace {

constexpr std::size_t MaxJobs = 4; // waiting pictures: 2 MB each
// What the text says of every picture: the colours where screen_context.cpp looks.
struct Probe {
    const char* name;
    int x, y;
};
constexpr std::array<Probe, 14> Probes{{{"bandeau", 960, 10}, {"papier", 1908, 420}, {"bourse", 1704, 1042}, {"bourseH", 1704, 94},
                                        {"icone", 1556, 1014}, {"fin", 236, 38}, {"finB", 236, 86}, {"nom", 200, 30},
                                        {"nomB", 360, 141}, {"camera", 1848, 42}, {"touches", 1752, 54}, {"onglet", 474, 716},
                                        {"haut", 960, 130}, {"bas", 960, 1070}}};

} // namespace

std::vector<std::uint8_t> QoiBytes(const std::uint8_t* rgba, int width, int height) {
    std::vector<std::uint8_t> out{'q', 'o', 'i', 'f'};
    out.reserve(std::size_t(width) * std::size_t(height));
    for (const int v : {width, height})
        for (int shift = 24; shift >= 0; shift -= 8)
            out.push_back(std::uint8_t(v >> shift));
    out.push_back(3); // channels
    out.push_back(0); // sRGB
    struct Pixel {
        std::uint8_t r = 0, g = 0, b = 0, a = 0;
        bool operator==(const Pixel&) const = default;
    };
    std::array<Pixel, 64> index{};
    Pixel last{0, 0, 0, 255};
    int run = 0;
    const auto flush = [&] {
        if (run)
            out.push_back(std::uint8_t(0xC0 | (run - 1)));
        run = 0;
    };
    for (std::size_t i = 0; i < std::size_t(width) * std::size_t(height); ++i) {
        const Pixel p{rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2], 255};
        if (p == last) {
            if (++run == 62)
                flush();
            continue;
        }
        flush();
        const auto slot = std::size_t(p.r * 3 + p.g * 5 + p.b * 7 + p.a * 11) % 64;
        const auto dr = std::int8_t(p.r - last.r), dg = std::int8_t(p.g - last.g), db = std::int8_t(p.b - last.b);
        const int drg = dr - dg, dbg = db - dg;
        if (index[slot] == p) {
            out.push_back(std::uint8_t(slot));
        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
            out.push_back(std::uint8_t(0x40 | (dr + 2) << 4 | (dg + 2) << 2 | (db + 2)));
        } else if (dg >= -32 && dg <= 31 && drg >= -8 && drg <= 7 && dbg >= -8 && dbg <= 7) {
            out.push_back(std::uint8_t(0x80 | (dg + 32)));
            out.push_back(std::uint8_t((drg + 8) << 4 | (dbg + 8)));
        } else {
            out.insert(out.end(), {0xFE, p.r, p.g, p.b});
        }
        index[slot] = last = p;
    }
    flush();
    out.insert(out.end(), {0, 0, 0, 0, 0, 0, 0, 1});
    return out;
}

Witness::Witness(std::filesystem::path folder) : folder_{std::move(folder)} {
    if (folder_.empty())
        return;
    saving_ = true;
    thread_ = std::thread{[this] {
        try {
            Run();
        } catch (...) {
        }
        saving_ = false;
    }};
}

Witness::~Witness() {
    {
        std::scoped_lock lock{mutex_};
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable())
        thread_.join();
}

void Witness::See(const std::uint8_t* rgba, const Seen& seen, int status, int page, std::int64_t us) {
    if (!saving_)
        return;
    if (!start_)
        start_ = us;
    const bool changed = seen_ != seen;
    bool keep = false;
    if (rgba && !full_) {
        WitnessChoice::Print print{};
        for (int j = 0; j < WitnessChoice::High; ++j)
            for (int i = 0; i < WitnessChoice::Wide; ++i) {
                const auto at = (std::size_t(j * 60 + 30) * ScreenWidth + std::size_t(i * 60 + 30)) * 4;
                print[std::size_t(j * WitnessChoice::Wide + i)] = std::uint8_t((rgba[at] + 2 * rgba[at + 1] + rgba[at + 2]) / 4);
            }
        {
            std::scoped_lock lock{mutex_};
            keep = jobs_.size() < MaxJobs;
        }
        keep = keep && choice_.Keep(seen, print, us);
    }
    if (!keep && !changed && status == last_status_ && page == last_page_)
        return;
    seen_ = seen;
    last_status_ = status;
    last_page_ = page;
    Job job;
    char text[96];
    std::snprintf(text, sizeof text, "%lld ms %s splash=%d page=%d statut=%d", static_cast<long long>((us - start_) / 1000),
                  ScreenName(seen.screen), seen.splash == Splash::None ? -1 : int(seen.splash), page, status);
    job.line = text;
    for (const auto& p : Probes) {
        if (!rgba)
            break;
        const auto* c = rgba + (std::size_t(p.y) * ScreenWidth + std::size_t(p.x)) * 4;
        std::snprintf(text, sizeof text, " %s=%02X%02X%02X", p.name, c[0], c[1], c[2]);
        job.line += text;
    }
    std::scoped_lock lock{mutex_};
    if (keep) {
        job.pixels.resize(std::size_t(Width) * Height * 4);
        auto* to = job.pixels.data();
        for (int y = 0; y < ScreenHeight; y += 2)
            for (int x = 0; x < ScreenWidth; x += 2, to += 4)
                std::copy_n(rgba + (std::size_t(y) * ScreenWidth + std::size_t(x)) * 4, 4, to);
        std::snprintf(text, sizeof text, "%04d-%s.qoi", ++number_, ScreenName(seen.screen));
        job.name = text;
        job.line += std::string(" image=") + text;
    }
    jobs_.push_back(std::move(job));
    wake_.notify_one();
}

void Witness::Run() {
    std::error_code error;
    std::filesystem::create_directories(folder_, error);
    if (error)
        return;
    const auto session = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const auto prefix = std::to_string(session) + "-";
    std::size_t files = 0;
    std::uintmax_t bytes = 0;
    for (std::filesystem::directory_iterator it{folder_, error}, end; !error && it != end; it.increment(error)) {
        std::error_code ignored;
        const auto size = it->file_size(ignored);
        files += it->path().extension() == ".qoi";
        bytes += ignored ? 0 : size;
    }
    std::ofstream{folder_ / "LISEZMOI.txt"}
        << "Images de l'ecran du haut gardees par le paquet de TEST de Tomodachi Life Companion.\n"
           "Elles restent sur cet appareil. Elles peuvent montrer des noms. Effacer ce dossier efface tout.\n";
    std::ofstream text{folder_ / (prefix + "journal.txt"), std::ios::app};
    text << "TLC witness, couleurs sRGB lues dans l'image 1920 x 1080\n";
    for (;;) {
        Job job;
        {
            std::unique_lock lock{mutex_};
            wake_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
            if (jobs_.empty())
                return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        text << job.line << '\n' << std::flush;
        if (job.pixels.empty() || full_)
            continue;
        const auto data = QoiBytes(job.pixels.data(), Width, Height);
        if (files >= AllFiles || bytes + data.size() > AllBytes) {
            full_ = true;
            text << "quota atteint : plus d'images\n" << std::flush;
            continue;
        }
        std::ofstream out{folder_ / (prefix + job.name), std::ios::binary};
        out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
        ++files;
        bytes += data.size();
    }
}

} // namespace tlc
