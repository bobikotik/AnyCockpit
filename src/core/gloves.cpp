#include "core/gloves.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>

#include "core/config.h"

namespace anycockpit {

// "back" is everything that no other zone covers. Later ones lie on top of earlier ones.
const std::vector<std::string> kGloveZones{"back", "palm", "fingertips", "cuff", "strap", "hand_plate", "knuckles", "finger_plates", "lines"};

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
