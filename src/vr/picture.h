// The stereo picture of one ScenePanel, drawn again only when the old one would look wrong.
#pragma once

#include <array>

#include "vr/backend.h"

namespace anycockpit {

class Picture {
public:
    bool create(Renderer& renderer, float radius);
    bool ready() const { return target_ >= 0; }
    // Returns whether it was drawn. `head` is what the panel turns to.
    bool update(Renderer& renderer, const ScenePanel& scene, Vec3 head, const std::array<Vec3, 2>& eyes);
    const Panel& panel() const { return panel_; }  // where the picture belongs; it stays there until the next drawing
    int target() const { return target_; }

private:
    bool outdated(const Renderer& renderer, const ScenePanel& scene, const std::array<Vec3, 2>& eyes) const;

    int target_ = -1;
    bool drawn_ = false;
    Panel panel_;
    ScenePanel scene_;  // as drawn
    std::array<Vec3, 2> eyes_;
    Color tint_;
    Style style_{};
};

}  // namespace anycockpit
