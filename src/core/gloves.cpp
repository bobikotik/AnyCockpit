#include "core/gloves.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>

#include "core/config.h"

namespace anycockpit {

// "back" is everything that no other zone covers. Later ones lie on top of earlier ones.
const std::vector<std::string> kGloveZones{"back", "palm", "fingertips", "cuff", "strap", "hand_plate", "knuckles", "finger_plates", "lines"};

namespace {

float brightness(Vec3 c) { return 0.21f * c.x + 0.72f * c.y + 0.07f * c.z; }

// Without "dye" in the file: the fabric is the main colour, what stands out on it the second one.
Dye usual_dye(const std::string& zone) {
    if (zone == "back" || zone == "cuff") return Dye::Main;
    return zone == "strap" || zone == "hand_plate" || zone == "knuckles" || zone == "finger_plates" ? Dye::Second : Dye::None;
}

// The others of the dye are as much darker than this one as in the file.
const GloveZone* leading(const Glove& glove, Dye dye) {
    if (const auto back = glove.zones.find("back"); dye == Dye::Main && back != glove.zones.end() && back->second.dye == dye) return &back->second;
    const GloveZone* best = nullptr;
    for (const auto& [name, z] : glove.zones)
        if (z.dye == dye && z.finish != Finish::Light && (!best || brightness(z.color) > brightness(best->color))) best = &z;
    return best;
}

}  // namespace

Glove painted(Glove glove, const Paint& paint) {
    for (const auto& [dye, color] : {std::pair{Dye::Main, paint.main}, std::pair{Dye::Second, paint.second}}) {
        const GloveZone* lead = leading(glove, dye);
        if (!color || !lead) continue;
        const float full = std::max(brightness(lead->color), 1e-4f);
        for (auto& [name, z] : glove.zones)
            if (z.dye == dye) z.color = *color * std::clamp(brightness(z.color) / full, 0.35f, 1.0f);
    }
    return glove;
}

Vec3 color_of(const Glove& glove, bool second) {
    const GloveZone* lead = leading(glove, second ? Dye::Second : Dye::Main);
    return lead ? lead->color : Vec3{};
}

Glove parse_glove(const std::string& id, const std::string& text) {
    try {
        const auto j = nlohmann::json::parse(text, nullptr, true, true);
        Glove g{id, j.at("name").get<std::string>(), {}};
        for (const auto& [zone, z] : j.at("zones").items()) {
            if (std::find(kGloveZones.begin(), kGloveZones.end(), zone) == kGloveZones.end()) throw std::runtime_error("there is no zone \"" + zone + "\"");
            GloveZone made;
            const std::string finish = z.value("finish", "fabric");
            if (finish == "leather") made.finish = Finish::Leather;
            else if (finish == "hard") made.finish = Finish::Hard;
            else if (finish == "light") made.finish = Finish::Light;
            else if (finish != "fabric") throw std::runtime_error(zone + ": finish must be fabric, leather, hard or light");
            if (made.finish != Finish::Light) {
                const auto& c = z.at("color");
                made.color = {c.at(0).get<float>(), c.at(1).get<float>(), c.at(2).get<float>()};
            }
            made.raise = z.value("raise_mm", 0.0f) / 1000;
            if (!(made.raise >= 0 && made.raise <= 0.005f)) throw std::runtime_error(zone + ": raise_mm must be 0..5");
            const std::string dye = z.value("dye", "");
            if (dye.empty()) made.dye = usual_dye(zone);
            else if (dye == "main" || dye == "second") made.dye = dye == "main" ? Dye::Main : Dye::Second;
            else if (dye != "none") throw std::runtime_error(zone + ": dye must be main, second or none");
            g.zones[zone] = made;
        }
        if (!g.zones.count("back")) throw std::runtime_error("the zone \"back\" is missing");
        return g;
    } catch (const std::exception& e) {
        throw std::runtime_error("glove '" + id + "': " + e.what());
    }
}

std::vector<Glove> load_gloves(const std::filesystem::path& folder) {
    std::vector<Glove> gloves;
    for (const auto& e : std::filesystem::directory_iterator(folder)) {
        if (e.path().extension() != ".json") continue;
        std::ifstream file(e.path(), std::ios::binary);
        gloves.push_back(parse_glove(e.path().stem().string(), {std::istreambuf_iterator<char>(file), {}}));
    }
    std::sort(gloves.begin(), gloves.end(), [](const Glove& a, const Glove& b) {
        return std::pair(a.id != kDefaultGlove, a.name) < std::pair(b.id != kDefaultGlove, b.name);
    });
    gloves.push_back({"plain", "Like the controls", {}});
    return gloves;
}

}  // namespace anycockpit
