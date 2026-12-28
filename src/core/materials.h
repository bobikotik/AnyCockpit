// What the controls are made of in the style "metal". A material is a file assets/materials/<id>.json with a colour and a
// finish for every kind of part, so one can be added without building anything. The parts are told apart by the greys of the
// models; what has a colour of its own, such as triggers and warning buttons, keeps it.
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/math.h"
#include "core/style.h"

namespace anycockpit {

enum class Surface { Plain = 0, Metal = 1, Brushed = 2, Paint = 3, Rubber = 4, Carbon = 5, Wood = 6, Leather = 7 };  // as in the shader; Plain: by its colour

struct Coat {
    Vec3 color;  // linear RGB
    Surface surface = Surface::Plain;
    bool operator==(const Coat&) const = default;
};

struct Material {
    std::string id, name;
    std::map<std::string, Coat> parts;  // see kMaterialParts; those left out look like steel
    bool light() const;  // dark letters are needed on it
};

constexpr const char* kDefaultMaterial = "steel";
extern const std::vector<std::string> kMaterialParts;

// In other colours: the main one is that of the body, the second that of the grips.
Material painted(Material material, const Paint& paint);
// What it looks like now, whether the file says so or not.
Vec3 color_of(const Material& material, bool second);

bool colourful(Vec3 color);  // of the parts of a model: these keep their colour, whatever the material
// The coat of a piece of a model: `node` and `color` are those in the file.
Coat coat_of(const Material& material, const std::string& node, Vec3 color);

Material parse_material(const std::string& id, const std::string& text);  // throws std::runtime_error
// The default first; it is there even if the folder is not. Files that cannot be used are left out and named in `problems`.
std::vector<Material> load_materials(const std::filesystem::path& folder, std::vector<std::string>& problems);

}  // namespace anycockpit
