// SPDX-License-Identifier: GPL-3.0-or-later
// Moves the game's bodies: the bones of a skeleton at a moment of an animation, and the models they carry.
// Reading the files is bfres.h. No Eden dependency.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "bfres.h"

namespace tlc {

// Where each bone is, in the space of the skeleton's model.
using BonePose = std::map<std::string, Affine, std::less<>>;

// The skeleton of `model` (read with its bones) at a frame of `move`, which loops. What the animation
// does not give stays at rest; a null `move` is the whole rest.
BonePose PoseAt(const Model& model, const Animation* move, float frame);

// The meshes of a model (read with its bones) carried by a pose: same triangles, moved corners and
// normals. The bones are matched by name; one the pose does not have follows its parent.
std::vector<ModelMesh> Carried(const Model& model, const BonePose& pose);

// How the feet of a walk meet the ground. `foot`: a bone; the ground goes back under it while it is the
// lower of the two. The length of a whole loop, in units along z: a figure that goes that far in one loop
// does not slide. 0 when the animation does not walk.
float StrideOf(const Model& skeleton, const Animation& walk, std::string_view left_foot, std::string_view right_foot);

} // namespace tlc
