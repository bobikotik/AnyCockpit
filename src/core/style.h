#pragma once

#include <optional>

#include "core/math.h"

namespace anycockpit {

// Colours chosen by the player for the controls or the gloves; what is not set stays as in the file.
struct Paint {
    std::optional<Vec3> main, second;  // linear RGB
    bool operator==(const Paint&) const = default;
};

enum class Style {
    Hologram,  // translucent, with luminous edges
    Metal,     // opaque, with reflections
};

enum class Wrist { None, Left, Right };  // where the watch is worn

}  // namespace anycockpit
