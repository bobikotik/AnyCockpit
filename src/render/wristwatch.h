// A watch round the wrist of a hand model. It is fitted to the model, whatever gloves the hand wears.
#pragma once

#include "render/model.h"

namespace anycockpit {

struct Wristwatch {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    Pose face;  // its middle, relative to the wrist bone: +X to the right for the reader, +Y out of the face, +Z down
};

// `painted`: in colours of its own, like the gloves; otherwise it looks like the controls.
// Everything is relative to the wrist bone. Empty if the model has no wrist.
Wristwatch make_wristwatch(const HandMesh& hand, bool right, bool painted);

}  // namespace anycockpit
