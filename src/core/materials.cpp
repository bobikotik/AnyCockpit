#include "core/materials.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "core/config.h"

namespace anycockpit {

// "body": bases and panels. "grip": handles, rims and knobs, without it like the body. "parts": the mechanics.
// "trim": bright rings and marks. "inset": the darkest, such as pads under the fingers.
const std::vector<std::string> kMaterialParts{"body", "grip", "parts", "trim", "inset"};

namespace {

// Between the greys of the models: 0.02, 0.06, 0.35 and 0.8.
constexpr float kInset = 0.035f, kBody = 0.15f, kParts = 0.55f, kBodyGrey = 0.07f;

const char* const kSurfaces[] = {"", "metal", "brushed", "paint", "rubber", "carbon", "wood", "leather"};

float strongest(Vec3 c) { return std::max({c.x, c.y, c.z}); }

}  // namespace

bool colourful(Vec3 c) { return strongest(c) - std::min({c.x, c.y, c.z}) >= 0.1f; }

bool Material::light() const {
    const auto body = parts.find("body");
    return body != parts.end() && 0.21f * body->second.color.x + 0.72f * body->second.color.y + 0.07f * body->second.color.z > 0.2f;
}

Material painted(Material m, const Paint& paint) {
    const Coat body = m.parts.count("body") ? m.parts.at("body") : Coat{{0.055f, 0.06f, 0.07f}, Surface::Metal};
    if (paint.main) m.parts["body"] = {*paint.main, body.surface};
    if (paint.second) m.parts["grip"] = {*paint.second, m.parts.count("grip") ? m.parts.at("grip").surface : body.surface};
    return m;
}

Vec3 color_of(const Material& m, bool second) {
    if (const auto grip = m.parts.find("grip"); second && grip != m.parts.end()) return grip->second.color;
    const auto body = m.parts.find("body");
    return body != m.parts.end() ? body->second.color : Vec3{0.055f, 0.06f, 0.07f};
}

Coat coat_of(const Material& material, const std::string& node, Vec3 color) {
    if (colourful(color)) return {color};
    const float high = strongest(color);
    const bool still = node.starts_with("base") || node.starts_with("block");
    std::string part = high < kInset ? "inset" : high < kBody ? (still ? "body" : "grip") : high < kParts ? "parts" : "trim";
    if (part == "grip" && !material.parts.count(part)) part = "body";
    const auto coat = material.parts.find(part);
    if (coat == material.parts.end()) return {color};
    if (part != "body" || node != "block") return coat->second;
    // The fields and keys of a panel differ a little in brightness, that is how they are seen.
    const float k = high / kBodyGrey;
    const Vec3 c = coat->second.color * k;
    return {{std::min(c.x, 1.0f), std::min(c.y, 1.0f), std::min(c.z, 1.0f)}, coat->second.surface};
}

Material parse_material(const std::string& id, const std::string& text) {
    try {
        const auto j = nlohmann::json::parse(text, nullptr, true, true);
        Material m{id, j.at("name").get<std::string>(), {}};
        for (const auto& [part, p] : j.at("parts").items()) {
            if (std::find(kMaterialParts.begin(), kMaterialParts.end(), part) == kMaterialParts.end()) throw std::runtime_error("there is no part \"" + part + "\"");
            const std::string surface = p.value("finish", "metal");
            const auto known = std::find(std::begin(kSurfaces) + 1, std::end(kSurfaces), surface);
            if (known == std::end(kSurfaces)) throw std::runtime_error(part + ": finish must be metal, brushed, paint, rubber, carbon, wood or leather");
            const auto& c = p.at("color");
            const Vec3 color{c.at(0).get<float>(), c.at(1).get<float>(), c.at(2).get<float>()};
            if (!(std::min({color.x, color.y, color.z}) >= 0 && strongest(color) <= 1)) throw std::runtime_error(part + ": color must be 0..1");
            m.parts[part] = {color, static_cast<Surface>(known - std::begin(kSurfaces))};
        }
        return m;
    } catch (const std::exception& e) {
        throw std::runtime_error("material '" + id + "': " + e.what());
    }
}

std::vector<Material> load_materials(const std::filesystem::path& folder, std::vector<std::string>& problems) {
    std::vector<Material> all;
    std::error_code missing;
    for (const auto& e : std::filesystem::directory_iterator(folder, missing)) {
        if (e.path().extension() != ".json") continue;
        try {
            std::ifstream file(e.path(), std::ios::binary);
            const auto id = e.path().stem().u8string();
            all.push_back(parse_material({id.begin(), id.end()}, {std::istreambuf_iterator<char>(file), {}}));
        } catch (const std::exception& error) {
            problems.push_back(error.what());
        }
    }
    if (std::none_of(all.begin(), all.end(), [](const Material& m) { return m.id == kDefaultMaterial; })) all.push_back({kDefaultMaterial, "Steel", {}});
    std::sort(all.begin(), all.end(), [](const Material& a, const Material& b) {
        return std::pair(a.id != kDefaultMaterial, a.name) < std::pair(b.id != kDefaultMaterial, b.name);
    });
    return all;
}

}  // namespace anycockpit
