// SPDX-License-Identifier: GPL-3.0-or-later
#include "skeleton.h"

#include <algorithm>
#include <cmath>

namespace tlc {

BonePose PoseAt(const Model& model, const Animation* move, float frame) {
    BonePose out;
    std::map<std::string_view, const AnimationBone*> moved;
    if (move) {
        for (const auto& b : move->bones)
            moved.emplace(b.name, &b);
        const float loop = float(std::max(move->frames, 1));
        frame = std::isfinite(frame) ? frame - std::floor(frame / loop) * loop : 0;
    }
    std::vector<Affine> world;
    world.reserve(model.bones.size());
    for (const auto& bone : model.bones) {
        BonePlace at = bone.rest;
        if (const auto found = moved.find(bone.name); found != moved.end()) {
            const auto& b = *found->second;
            if (b.scale)
                at.scale = b.base.scale;
            if (b.move)
                at.at = b.base.at;
            if (b.turn)
                at.turn = b.base.turn, at.euler = b.base.euler;
            for (const auto& c : b.curves) {
                const float v = c.At(frame);
                if (c.target < 3)
                    at.scale[c.target] = v;
                else if (c.target < 6)
                    at.at[c.target - 3u] = v;
                else if (c.target < 10)
                    at.turn[c.target - 6u] = v;
            }
        }
        const auto here = at.Matrix();
        world.push_back(bone.parent >= 0 && std::size_t(bone.parent) < world.size() ? world[std::size_t(bone.parent)] * here
                                                                                  : here);
        out.emplace(bone.name, world.back());
    }
    return out;
}

std::vector<ModelMesh> Carried(const Model& model, const BonePose& pose) {
    std::vector<Affine> world, go; // where each bone is; from rest to there
    for (const auto& bone : model.bones) {
        if (const auto found = pose.find(bone.name); found != pose.end())
            world.push_back(found->second);
        else if (bone.parent >= 0 && std::size_t(bone.parent) < world.size())
            world.push_back(world[std::size_t(bone.parent)] * bone.rest.Matrix());
        else
            world.push_back(bone.world);
        const auto back = bone.world.Inverse();
        go.push_back(back ? world.back() * *back : Affine{});
    }
    auto out = model.meshes;
    for (auto& mesh : out) {
        if (mesh.holds.size() != mesh.at.size())
            continue;
        for (std::size_t v = 0; v < mesh.at.size(); ++v) {
            Vec3 at, up;
            for (std::size_t k = 0; k < 4; ++k) {
                const float share = mesh.holds[v].share[k];
                if (share <= 0 || mesh.holds[v].bone[k] >= go.size())
                    continue;
                const auto& m = go[mesh.holds[v].bone[k]];
                const Vec3 p = m.Move(mesh.at[v]), n = m.Turn(mesh.normal[v]);
                at = {at.x + share * p.x, at.y + share * p.y, at.z + share * p.z};
                up = {up.x + share * n.x, up.y + share * n.y, up.z + share * n.z};
            }
            mesh.at[v] = at;
            mesh.normal[v] = up;
        }
    }
    return out;
}

float StrideOf(const Model& skeleton, const Animation& walk, std::string_view left_foot, std::string_view right_foot) {
    float back = 0;
    Vec3 was[2]{};
    const int steps = std::clamp(walk.frames, 0, 1 << 12);
    for (int i = 0; i <= steps; ++i) {
        const auto pose = PoseAt(skeleton, &walk, float(i % std::max(steps, 1)));
        const auto l = pose.find(left_foot), r = pose.find(right_foot);
        if (l == pose.end() || r == pose.end())
            return 0;
        const Vec3 now[2]{l->second.Move({}), r->second.Move({})};
        const int low = now[0].y + was[0].y <= now[1].y + was[1].y ? 0 : 1; // the one that carries
        if (i > 0)
            back += was[low].z - now[low].z;
        was[0] = now[0], was[1] = now[1];
    }
    return std::max(back, 0.f);
}

} // namespace tlc
