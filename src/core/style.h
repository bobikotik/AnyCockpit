#pragma once

#include <optional>
#include <string>
#include <utility>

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

// What controls look like.
struct Cover {
    Style style = Style::Hologram;
    std::string material = "steel";  // id of a Material: what they are made of in metal
    Paint paint;
    bool operator==(const Cover&) const = default;
    // Another material comes in its own colours.
    void use_material(const std::string& id) {
        style = Style::Metal;
        if (std::exchange(material, id) != id) paint = {};
    }
};

using WindowName = std::string;  // what a control shows of the desktop: "Discord.exe", or "screen:1"

enum class Wrist { None, Left, Right };  // where the watch is worn

}  // namespace anycockpit
