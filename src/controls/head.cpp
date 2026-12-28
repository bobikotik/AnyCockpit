#include "controls/head.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace anycockpit {

Head parse_head(const std::string& id, const std::string& text) {
    try {
        const auto j = nlohmann::json::parse(text, nullptr, true, true);
        Head h;
        h.id = id;
        h.name = j.at("name").get<std::string>();
        h.controllers = j.at("controllers").get<std::vector<std::string>>();
        h.shape.face_deg = j.at("face_deg").get<float>();
        h.shape.face_roll_deg = j.value("face_roll_deg", 0.0f);
        h.shape.trigger_pivot = vec3(j.at("trigger").at("pivot"));
        h.shape.trigger_swing = j.at("trigger").at("swing_deg").get<float>();
        h.shape.stick_pivot = vec3(j.at("ministick").at("pivot"));
        if (j.contains("palm")) h.palm = translation(vec3(j["palm"].at("position"))) * rotation({1, 0, 0}, j["palm"].at("tilt_deg").get<float>());
        return h;
    } catch (const std::exception& e) {
        throw std::runtime_error("head '" + id + "': " + e.what());
    }
}

std::vector<Head> load_heads(const std::filesystem::path& folder, std::vector<std::string>& problems) {
    std::vector<Head> all;
    std::error_code missing;
    for (const auto& e : std::filesystem::directory_iterator(folder, missing)) {
        if (!e.is_directory()) continue;
        try {
            std::ifstream file(e.path() / "head.json", std::ios::binary);
            const auto id = e.path().filename().u8string();
            all.push_back(parse_head({id.begin(), id.end()}, {std::istreambuf_iterator<char>(file), {}}));
            all.back().model = e.path() / "model.glb";
        } catch (const std::exception& error) {
            problems.push_back(error.what());
        }
    }
    std::sort(all.begin(), all.end(), [](const Head& a, const Head& b) { return std::pair(a.id != kDefaultHead, a.id) < std::pair(b.id != kDefaultHead, b.id); });
    return all;
}

size_t head_for(const std::vector<Head>& heads, const std::string& controller) {
    for (size_t n = 0; n < heads.size(); ++n)
        if (heads[n].id == controller || std::count(heads[n].controllers.begin(), heads[n].controllers.end(), controller)) return n;
    return 0;
}

}  // namespace anycockpit
