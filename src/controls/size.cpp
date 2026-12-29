#include "controls/size.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace anycockpit {

float size_of(const nlohmann::json& params) {
    const float size = params.value("size", 1.0f);
    if (!(size >= kSmallest - 1e-4f && size <= kLargest + 1e-4f)) throw std::runtime_error("size must be 0.6..2");
    return size;
}

float size_of(const Placement& c, const std::vector<Placement>& all) {
    const auto panel = std::find_if(all.begin(), all.end(), [&](const Placement& p) { return !c.panel.empty() && p.id == c.panel; });
    return size_of(panel == all.end() ? c.params : panel->params);
}

SizeRange size_range(const nlohmann::json& params, const nlohmann::json& type) {
    if (!type.contains("width")) return {kSmallest, type.contains("head") ? kLargestHeld : kLargest};
    const float width = params.value("width", type["width"].get<float>());
    return {kNarrowest / width, kWidest / width};
}

void resize(nlohmann::json& params, const nlohmann::json& type, float size) {
    const auto rounded = [](float v) { return std::round(v * 100.0) / 100.0; };
    if (type.contains("width")) params["width"] = rounded(std::clamp(params.value("width", type["width"].get<float>()) * size, kNarrowest, kWidest)), size = 1;
    if (rounded(size) == 1) params.erase("size");
    else params["size"] = rounded(size);
}

bool has_height(const nlohmann::json& type) {
    return type.contains("head") && !type["head"].contains("apart") && (type.contains("foot") || type.contains("pivot"));
}
bool has_length(const nlohmann::json& type) { return has_height(type) && type.contains("travel"); }

Sized sized(nlohmann::json params, float size) {
    if (!params.contains("head") || params["head"].contains("apart")) return {std::move(params), size, {size, size, size}, {}};
    const auto part = [&](const char* key, bool can, float low, float high) {
        const float v = can ? params.value(key, 1.0f) : 1.0f;
        if (!(v >= low - 1e-4f && v <= high + 1e-4f)) throw std::runtime_error(std::string(key) + " is out of range");
        return v;
    };
    const Vec3 by{size, size * part("base_height", has_height(params), kFlat, kHighest), size * part("base_length", has_length(params), kShortBase, kLongBase)};
    const auto times = [&](Vec3 v) { return Vec3{v.x * by.x, v.y * by.y, v.z * by.z}; };
    const auto put = [](nlohmann::json& to, Vec3 v) { to = {v.x, v.y, v.z}; };
    // Where the handle stands on the base.
    const Vec3 foot = params.contains("foot") ? vec3(params["foot"]) : params.contains("pivot") ? vec3(params["pivot"]) : Vec3{};
    const Vec3 shift = times(foot) - foot;
    for (const char* key : {"pivot", "travel", "scale"})
        if (params.contains(key)) put(params[key], times(vec3(params[key])));
    if (params.contains("gap")) params["gap"] = params["gap"].get<float>() * by.x;
    if (params.contains("selector")) {
        nlohmann::json& s = params["selector"];
        put(s["center"], times(vec3(s["center"])));
        s["step"] = s["step"].get<float>() * by.x;
        s["half"][0] = s["half"][0].get<float>() * by.x, s["half"][1] = s["half"][1].get<float>() * by.z;
    }
    put(params["grip"]["center"], vec3(params["grip"]["center"]) + shift);
    put(params["head"]["position"], vec3(params["head"]["position"]) + shift);
    return {std::move(params), 1, by, shift};
}

}  // namespace anycockpit
