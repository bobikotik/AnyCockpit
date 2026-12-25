// Looks of the hands. A glove is a file assets/gloves/<id>.json that says how the zones of the hand look, so one can be
// added without building anything. The shape is the hand model of SteamVR, see render/glove.h.
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/math.h"
#include "core/style.h"

namespace anycockpit {

enum class Finish { Fabric = 1, Leather = 2, Hard = 3, Light = 4 };  // Light shines in the colour of the profile

enum class Dye { None, Main, Second };  // which colour of the player a zone takes

struct GloveZone {
    Vec3 color;  // linear RGB; not used by Light
    Finish finish = Finish::Fabric;
    float raise = 0;  // metres above the hand
    Dye dye = Dye::None;
};

struct Glove {
    std::string id, name;
    std::map<std::string, GloveZone> zones;  // see kGloveZones; without any the hand looks like the controls
};

constexpr const char* kDefaultGlove = "neutral";
extern const std::vector<std::string> kGloveZones;

// In other colours. A zone that is darker than the leading one of its dye stays darker.
Glove painted(Glove glove, const Paint& paint);
Vec3 color_of(const Glove& glove, bool second);  // of the leading zone: the back of the hand, or the brightest one

Glove parse_glove(const std::string& id, const std::string& text);       // throws std::runtime_error
std::vector<Glove> load_gloves(const std::filesystem::path& folder);     // throws likewise; the default first, the plain hand last

}  // namespace anycockpit
