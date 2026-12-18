// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The model reader, on a file made up here;
// with a RomFS, on every model that an outdoor object of the catalogue names (counts only are printed).
namespace bfres_test {

struct Bone {
    int parent;
    float turn[4], move[3];
    float scale = 1;
};
struct Corner {
    float x, y, z;
    int matrix = 0; // skin 1
};
struct Shape {
    const char* name;
    int material, bone, skin;
    std::vector<Corner> corners;
    std::vector<std::vector<std::uint16_t>> lods;
    std::uint32_t number = 0x0203; // format of "_i0"
};
struct Material {
    const char* name;
    std::vector<std::pair<const char*, const char*>> textures, states;
    float red = 0.25f; // of const_color_albedo
    std::vector<std::pair<const char*, bool>> flags;             // options of the shader that are yes or no
    std::vector<std::pair<const char*, const char*>> choices;    // and those that are words
    std::vector<std::pair<const char*, std::vector<float>>> more; // other parameters
};
struct Plan {
    std::uint32_t turn_mode = 1; // Euler
    std::vector<Bone> bones;
    std::vector<std::uint16_t> smooth, rigid;
    std::vector<Material> materials;
    std::vector<Shape> shapes;
};

// A FRES 10.2 file, with the offsets bfres.cpp reads. Vertices: 32-bit places, 10-bit normals (up),
// half-float texture coordinates (x / 4, z / 4), and 8-bit matrix numbers. The indices of the last shape
// are the last bytes of the file.
class Writer {
public:
    Bytes Write(const std::vector<std::pair<std::string, Plan>>& models) {
        out_.assign(0xE0, 0);
        std::copy_n("FRES    ", 8, out_.begin());
        Put(8, 0x000A0202, 4);
        Put(12, 0xFEFF, 2);
        Put(0xDC, models.size(), 2);
        const auto pool = Room(16), list = Room(0x78 * models.size());
        Put(0xB0, pool, 8);
        Put(0x28, list, 8);
        Bytes data, indices;
        std::vector<std::pair<std::size_t, std::size_t>> later; // place of an index offset, its value
        for (std::size_t m = 0; m < models.size(); ++m)
            WriteModel(list + 0x78 * m, models[m].first, models[m].second, data, indices, later);
        for (const auto& [at, value] : later)
            Put(at, data.size() + value, 4);
        Put(pool + 8, out_.size(), 8);
        out_.insert(out_.end(), data.begin(), data.end());
        out_.insert(out_.end(), indices.begin(), indices.end());
        Put(0x1C, out_.size(), 4);
        return out_;
    }

private:
    void Put(std::size_t at, std::uint64_t v, int n) {
        for (int i = 0; i < n; ++i)
            out_[at + std::size_t(i)] = std::uint8_t(v >> (8 * i));
    }
    void PutFloat(std::size_t at, float v) { Put(at, std::bit_cast<std::uint32_t>(v), 4); }
    static void Add(Bytes& b, std::uint64_t v, int n) {
        for (int i = 0; i < n; ++i)
            b.push_back(std::uint8_t(v >> (8 * i)));
    }
    std::size_t Room(std::size_t n) {
        const auto at = (out_.size() + 7) & ~std::size_t(7);
        out_.resize(at + n);
        return at;
    }
    std::size_t Text(const std::string& s) {
        const auto at = Room(2 + s.size() + 1);
        Put(at, s.size(), 2);
        std::copy(s.begin(), s.end(), out_.begin() + std::ptrdiff_t(at + 2));
        return at;
    }
    std::size_t Keys(const std::vector<std::pair<const char*, const char*>>& list) {
        const auto at = Room(8 + 16 * (list.size() + 1));
        Put(at + 4, list.size(), 4);
        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto text = Text(list[i].first);
            Put(at + 8 + 16 * (i + 1) + 8, text, 8);
        }
        return at;
    }
    void WriteMaterial(std::size_t at, const Material& m) {
        std::copy_n("FMAT", 4, out_.begin() + std::ptrdiff_t(at));
        const auto link = [&](std::size_t from, std::size_t to) { Put(from, to, 8); }; // `to` grows out_ first
        link(at + 8, Text(m.name));
        const auto names = Room(8 * m.textures.size());
        for (std::size_t i = 0; i < m.textures.size(); ++i)
            link(names + 8 * i, Text(m.textures[i].second));
        link(at + 0x20, names);
        link(at + 0x38, Keys(m.textures));
        const auto info = Room(0x50), shader = Room(0x48), kinds = Room(16 * m.states.size()),
                   data = Room(8 * m.states.size()), counts = Room(2 * m.states.size()),
                   places = Room(2 * m.states.size());
        link(at + 0x10, info);
        link(info, shader);
        link(shader + 0x10, kinds);
        link(shader + 0x18, Keys(m.states));
        link(at + 0x40, data);
        link(at + 0x48, counts);
        link(at + 0x50, places);
        for (std::size_t i = 0; i < m.states.size(); ++i) {
            Put(kinds + 16 * i + 8, 2, 1);
            link(data + 8 * i, Text(m.states[i].second));
            Put(counts + 2 * i, 1, 2);
            Put(places + 2 * i, 8 * i, 2);
        }
        // The options, last first in the dictionary; their values in order, with the place of each.
        const std::size_t count = m.flags.size() + m.choices.size();
        std::vector<std::pair<const char*, const char*>> names_of(count);
        const auto bits = Room(m.flags.size() / 8 + 1), words = Room(8 * m.choices.size()), order = Room(2 * count);
        for (std::size_t i = 0; i < count; ++i) {
            const bool flag = i < m.flags.size();
            names_of[count - 1 - i].first = flag ? m.flags[i].first : m.choices[i - m.flags.size()].first;
            Put(order + 2 * i, count - 1 - i, 2);
            if (!flag)
                link(words + 8 * (i - m.flags.size()), Text(m.choices[i - m.flags.size()].second));
            else if (m.flags[i].second)
                out_[bits + i / 8] |= std::uint8_t(1 << i % 8);
        }
        link(shader + 0x40, Keys(names_of));
        link(info + 0x28, bits);
        link(info + 0x30, words);
        link(info + 0x38, order);
        Put(info + 0x46, m.flags.size(), 2);
        Put(info + 0x48, count, 2);
        // The first parameter, 4 bytes after the start of the values; the others, 16 bytes each, behind it.
        std::vector<std::pair<const char*, const char*>> called{{"const_color_albedo", ""}};
        for (const auto& [name, unused] : m.more)
            called.emplace_back(name, "");
        const auto parameter = Room(24 * called.size()), values = Room(20 + 16 * m.more.size());
        link(shader + 0x20, parameter);
        link(shader + 0x28, Keys(called));
        Put(parameter + 16, 4, 2);
        for (std::size_t i = 0; i < m.more.size(); ++i) {
            Put(parameter + 24 * (i + 1) + 16, 20 + 16 * i, 2);
            for (std::size_t k = 0; k < m.more[i].second.size(); ++k)
                PutFloat(values + 20 + 16 * i + 4 * k, m.more[i].second[k]);
        }
        link(at + 0x58, values);
        for (std::size_t k = 0; k < 4; ++k)
            PutFloat(values + 4 + 4 * k, k == 0 ? m.red : 0.25f * float(k + 1));
    }
    void WriteModel(std::size_t at, const std::string& name, const Plan& p, Bytes& data, Bytes& indices,
                    std::vector<std::pair<std::size_t, std::size_t>>& later) {
        std::copy_n("FMDL", 4, out_.begin() + std::ptrdiff_t(at));
        const auto label = Text(name);
        Put(at + 8, label, 8);
        const auto skeleton = Room(0x40), bones = Room(0x58 * p.bones.size()),
                   matrices = Room(2 * (p.smooth.size() + p.rigid.size()));
        Put(at + 0x18, skeleton, 8);
        Put(skeleton + 4, p.turn_mode << 12, 4);
        Put(skeleton + 0x10, bones, 8);
        Put(skeleton + 0x18, matrices, 8);
        Put(skeleton + 0x38, p.bones.size(), 2);
        Put(skeleton + 0x3A, p.smooth.size(), 2);
        Put(skeleton + 0x3C, p.rigid.size(), 2);
        for (std::size_t i = 0; i < p.bones.size(); ++i) {
            const auto bone = bones + 0x58 * i;
            Put(bone + 0x22, std::uint16_t(p.bones[i].parent), 2);
            for (std::size_t k = 0; k < 3; ++k) {
                PutFloat(bone + 0x30 + 4 * k, p.bones[i].scale);
                PutFloat(bone + 0x4C + 4 * k, p.bones[i].move[k]);
            }
            for (std::size_t k = 0; k < 4; ++k)
                PutFloat(bone + 0x3C + 4 * k, p.bones[i].turn[k]);
        }
        for (std::size_t i = 0; i < p.smooth.size() + p.rigid.size(); ++i)
            Put(matrices + 2 * i, i < p.smooth.size() ? p.smooth[i] : p.rigid[i - p.smooth.size()], 2);

        const auto materials = Room(0xB0 * p.materials.size()), shapes = Room(0x60 * p.shapes.size());
        Put(at + 0x28, shapes, 8);
        Put(at + 0x38, materials, 8);
        Put(at + 0x6A, p.shapes.size(), 2);
        Put(at + 0x6C, p.materials.size(), 2);
        for (std::size_t i = 0; i < p.materials.size(); ++i)
            WriteMaterial(materials + 0xB0 * i, p.materials[i]);
        for (std::size_t i = 0; i < p.shapes.size(); ++i)
            WriteShape(shapes + 0x60 * i, p.shapes[i], data, indices, later);
    }
    void WriteShape(std::size_t shape, const Shape& s, Bytes& data, Bytes& indices,
                    std::vector<std::pair<std::size_t, std::size_t>>& later) {
        const auto vertices = Room(0x58), meshes = Room(0x38 * s.lods.size()), attributes = Room(16 * 4),
                   sizes = Room(32), strides = Room(32), label = Text(s.name);
        std::copy_n("FSHP", 4, out_.begin() + std::ptrdiff_t(shape));
        std::copy_n("FVTX", 4, out_.begin() + std::ptrdiff_t(vertices));
        Put(shape + 8, label, 8);
        Put(shape + 0x10, vertices, 8);
        Put(shape + 0x18, meshes, 8);
        Put(shape + 0x52, std::uint64_t(s.material), 2);
        Put(shape + 0x54, std::uint64_t(s.bone), 2);
        Put(shape + 0x5A, std::uint64_t(s.skin), 1);
        Put(shape + 0x5B, s.lods.size(), 1);
        Put(vertices + 8, attributes, 8);
        Put(vertices + 0x30, sizes, 8);
        Put(vertices + 0x38, strides, 8);
        Put(vertices + 0x4C, 4, 1);
        Put(vertices + 0x4D, 2, 1);
        Put(vertices + 0x50, s.corners.size(), 4);
        Put(vertices + 0x56, 8, 2);
        const auto attribute = [&](std::size_t k, const char* key, std::uint32_t format, int offset, int buffer) {
            const auto text = Text(key);
            Put(attributes + 16 * k, text, 8);
            Put(attributes + 16 * k + 8, format, 4);
            Put(attributes + 16 * k + 12, std::uint64_t(offset), 2);
            Put(attributes + 16 * k + 14, std::uint64_t(buffer), 1);
        };
        attribute(0, "_p0", 0x1805, 0, 0);
        attribute(1, "_n0", 0x0E02, 0, 1);
        attribute(2, "_u0", 0x1205, 4, 1);
        attribute(3, "_i0", s.number, 8, 1);
        const auto align = [&] {
            while (data.size() % 8)
                data.push_back(0);
        };
        align();
        Put(vertices + 0x48, data.size(), 4);
        for (std::size_t k = 0; k < 2; ++k) {
            Put(sizes + 16 * k, 12 * s.corners.size(), 4);
            Put(strides + 16 * k, 12, 4);
        }
        for (const auto& c : s.corners)
            for (const float v : {c.x, c.y, c.z})
                Add(data, std::bit_cast<std::uint32_t>(v), 4);
        align();
        for (const auto& c : s.corners) {
            Add(data, 511u << 10, 4);
            Add(data, Half(c.x / 4), 2);
            Add(data, Half(c.z / 4), 2);
            Add(data, std::uint64_t(c.matrix), 4);
        }
        for (std::size_t l = 0; l < s.lods.size(); ++l) {
            const auto mesh = meshes + 0x38 * l;
            later.emplace_back(mesh + 0x20, indices.size());
            Put(mesh + 0x24, 3, 4);
            Put(mesh + 0x28, 1, 4);
            Put(mesh + 0x2C, s.lods[l].size(), 4);
            for (const auto v : s.lods[l])
                Add(indices, v, 2);
        }
    }
    static std::uint32_t Half(float v) {
        if (v == 0)
            return 0;
        int exponent = 0;
        const float part = std::frexp(std::abs(v), &exponent) * 2 - 1;
        return (v < 0 ? 0x8000u : 0u) | std::uint32_t(exponent + 14) << 10 | std::uint32_t(part * 1024);
    }

    Bytes out_;
};

constexpr float Quarter = 1.57079633f, Root = 0.70710678f;

// Two bones: the second hangs from the first and is turned a quarter around the height.
Plan TwoBones(std::uint32_t mode) {
    Plan p;
    p.turn_mode = mode;
    p.bones = {{-1, {0, 0, 0, 1}, {0, 1, 0}}, {0, {0, Quarter, 0, 1}, {2, 0, 0}}};
    if (mode == 0)
        p.bones[1] = {0, {0, Root, 0, Root}, {2, 0, 0}};
    p.smooth = {0};
    p.rigid = {1};
    p.materials = {{"mt_Body", {{"_a0", "Test_Body_Alb"}, {"_n0", "Test_Body_Nrm"}},
                    {{"gsys_render_state_mode", "mask"}, {"gsys_render_state_display_face", "both"},
                     {"gsys_dynamic_depth_shadow", "1"}}},
                   {"mt_GpuPickOnly", {}, {{"gpu_pick_only", "1"}}},
                   {"mt_Shadow", {}, {{"gsys_dynamic_depth_shadow_only", "1"}}}};
    const std::vector<Corner> corners{{1, 0, 0, 0}, {1, 0, 0, 1}, {0, 2, 0, 1}, {0, 0, 1, 0}};
    p.shapes = {{"Held", 0, 1, 0, corners, {{0, 2, 3, 0, 3, 1}, {3, 2, 0}}},
                {"Picked", 1, 0, 0, corners, {{0, 1, 2}}},
                {"Mixed", 2, 0, 1, corners, {{0, 1, 2}}}};
    return p;
}

bool Near(const tlc::Vec3& a, float x, float y, float z) {
    return std::abs(a.x - x) < 1e-5f && std::abs(a.y - y) < 1e-5f && std::abs(a.z - z) < 1e-5f;
}

void TestMadeUp() {
    for (const std::uint32_t mode : {0u, 1u}) {
        const Bytes file = Writer{}.Write({{"Other", TwoBones(1)}, {"Test", TwoBones(mode)}});
        CHECK((tlc::ModelNames(file) == std::vector<std::string>{"Other", "Test"}));
        const auto m = tlc::ReadModel(file, "Test");
        CHECK(m && m->name == "Test" && m->materials.size() == 3 && m->meshes.size() == 2); // "Picked" left out
        if (!m || m->meshes.size() != 2)
            return;
        const auto& held = m->meshes[0];
        CHECK(held.name == "Held" && held.index.size() == 6 && held.at.size() == 4 && held.normal.size() == 4);
        // A quarter turn around the height sends east (x) to north (-z), then (2, 0, 0) and (0, 1, 0).
        CHECK(Near(held.at[held.index[0]], 2, 1, -1) && Near(held.at[held.index[1]], 2, 3, 0) &&
              Near(held.at[held.index[2]], 3, 1, 0) && Near(held.normal[0], 0, 1, 0));
        CHECK(held.uv[0].size() == 4 && held.uv[0][0].x == 0.25f && held.uv[0][2].y == 0.25f && held.uv[1].empty());
        const auto& body = m->materials[held.material];
        CHECK(body.mode == tlc::ModelMaterial::Mode::Mask && body.both && body.casts && !body.shadow_only);
        CHECK(body.Texture("_a0") == "Test_Body_Alb" && body.Texture("_e0").empty());
        CHECK(body.color[0] == 0.25f && body.color[1] == 0.5f && body.color[2] == 0.75f);
        // Skin 1: matrix 0 is smooth (already in the model's space), matrix 1 is rigid (its bone's space).
        const auto& mixed = m->meshes[1];
        CHECK(mixed.at.size() == 3 && Near(mixed.at[0], 1, 0, 0) && Near(mixed.at[1], 2, 1, -1) &&
              Near(mixed.at[2], 2, 3, 0) && m->materials[mixed.material].shadow_only);
        CHECK(Near(m->low, 2, 1, -1) && Near(m->high, 3, 3, 0)); // the shadow's shape does not count
        // Another level of detail keeps only its vertices; past the last one, the last one.
        const auto far_off = tlc::ReadModel(file, "Test", 1), last = tlc::ReadModel(file, "Test", 9);
        CHECK(far_off && far_off->meshes[0].index.size() == 3 && far_off->meshes[0].at.size() == 3 && last &&
              last->meshes[0].index.size() == 3);
        CHECK(tlc::ReadModel(file, "") && tlc::ReadModel(file, "")->name == "Other" && !tlc::ReadModel(file, "Nope"));
    }
    // Euler angles turn around x first, then y, then z.
    auto p = TwoBones(1);
    p.bones[1] = {0, {Quarter, Quarter, 0, 1}, {0, -1, 0}};
    const auto turned = tlc::ReadModel(Writer{}.Write({{"Test", p}}), "Test");
    CHECK(turned && Near(turned->meshes[0].at[1], 2, 0, 0)); // up (y) to south (z), then to east (x)

    // Wrong in one place each: refused.
    const auto refused = [](auto&& change) {
        auto q = TwoBones(1);
        change(q);
        return !tlc::ReadModel(Writer{}.Write({{"Test", q}}), "Test");
    };
    CHECK(!refused([](Plan&) {}));
    { // a colour below zero has no meaning: none
        auto q = TwoBones(1);
        q.materials[q.shapes[0].material].red = -30;
        const auto m = tlc::ReadModel(Writer{}.Write({{"Test", q}}), "Test");
        CHECK(m && m->materials[m->meshes[0].material].color[0] == 0);
    }
    CHECK(refused([](Plan& q) { q.shapes[0].lods[0][1] = 4; }));     // no such vertex
    CHECK(refused([](Plan& q) { q.shapes[0].lods[0].pop_back(); })); // not whole triangles
    CHECK(refused([](Plan& q) { q.shapes[0].material = 3; }));
    CHECK(refused([](Plan& q) { q.shapes[0].bone = 2; }));
    CHECK(refused([](Plan& q) { q.shapes[2].corners[1].matrix = 2; }));
    CHECK(refused([](Plan& q) { q.rigid[0] = 2; }));
    CHECK(refused([](Plan& q) { q.bones[1].parent = 1; })); // its own parent
    CHECK(refused([](Plan& q) { q.bones[0].move[0] = std::nanf(""); }));
    CHECK(refused([](Plan& q) { q.turn_mode = 2; }));
    CHECK(refused([](Plan& q) { q.shapes[2].number = 0x0B02; })); // a matrix number that may be negative
}

void TestDamaged() {
    const Bytes good = Writer{}.Write({{"Test", TwoBones(1)}});
    std::size_t read = 0;
    for (std::size_t n = 0; n < good.size(); ++n) {
        Bytes cut(good.begin(), good.begin() + std::ptrdiff_t(n));
        read += tlc::ReadModel(cut, "Test").has_value(); // the header's size is enough to refuse
        if (n >= 0x20) { // and without it, every read is checked
            for (std::size_t k = 0; k < 4; ++k)
                cut[0x1C + k] = std::uint8_t(n >> (8 * k));
            read += tlc::ReadModel(cut, "Test").has_value();
        }
    }
    CHECK(read == 0);
    std::uint32_t rng = 61;
    std::size_t loose = 0;
    for (int i = 0; i < 20000; ++i) {
        auto bad = good;
        for (int k = 0; k < 1 + i % 4; ++k) {
            rng = rng * 1664525 + 1013904223;
            bad[(rng >> 8) % bad.size()] = std::uint8_t(rng >> 24);
        }
        (void)tlc::ModelNames(bad);
        const auto m = tlc::ReadModel(bad, i % 2 ? "" : "Test", i % 3);
        for (const auto& mesh : m ? m->meshes : std::vector<tlc::ModelMesh>{}) // whatever was read holds together
            for (const auto v : mesh.index)
                loose += v >= mesh.at.size() || mesh.normal.size() != mesh.at.size();
    }
    CHECK(loose == 0);
}

// Every model an outdoor object can have, at each level of detail.
void TestReal(const tlc::CatalogReader& read, const tlc::Catalog& catalog) {
    std::map<std::string, std::set<std::string>> wanted{{"Cliff00", {}}, {"Seashore", {}}, {"CurbStone", {}}};
    for (const auto& item : catalog.Items())
        if (item.model)
            wanted[item.model->file].insert(item.model->fmdl);
    std::size_t models = 0, missing = 0, triangles[3]{};
    for (const auto& [file, named] : wanted) {
        const auto packed = read("Model/" + file + ".bfres.zs");
        const auto plain = packed ? tlc::ZstdDecode(*packed, 64 << 20) : std::nullopt;
        if (!plain) {
            ++missing;
            continue;
        }
        const auto names = tlc::ModelNames(*plain);
        for (const auto& name : named)
            missing += std::find(names.begin(), names.end(), name) == names.end();
        for (const auto& name : names)
            for (int lod = 0; lod < 3; ++lod) {
                const auto m = tlc::ReadModel(*plain, name, lod);
                missing += !m;
                models += m && lod == 0;
                for (const auto& mesh : m ? m->meshes : std::vector<tlc::ModelMesh>{})
                    triangles[lod] += mesh.index.size() / 3;
            }
        if (file == "Cliff00" || file == "Seashore")
            CHECK(names.size() == 14); // the 14 masks of a coast, turned by quarters
        if (file == "CurbStone")
            CHECK(names.size() == 8);
    }
    std::printf("models: %zu in %zu files, %zu / %zu / %zu triangles, %zu unreadable\n", models, wanted.size(),
                triangles[0], triangles[1], triangles[2], missing);
    CHECK(missing == 0 && models > 180 && triangles[0] > triangles[1] && triangles[1] > triangles[2]);
}

} // namespace bfres_test

void TestBfres(const char*, const char* romfs, const char*) {
    bfres_test::TestMadeUp();
    bfres_test::TestDamaged();
    if (!romfs)
        return;
    const auto read = catalog_test::FolderReader(romfs);
    const auto catalog = tlc::Catalog::Load(read, "EUfr");
    CHECK(catalog.has_value());
    if (catalog)
        bfres_test::TestReal(read, *catalog);
}
