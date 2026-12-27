#include "controls/size.h"

#include <algorithm>
#include <stdexcept>

namespace anycockpit {

float size_of(const nlohmann::json& params) {
    const float size = params.value("size", 1.0f);
    if (!(size >= kSmallest - 1e-4f && size <= kLargest + 1e-4f)) throw std::runtime_error("size must be 0.6..1.3");
    return size;
}

float size_of(const Placement& c, const std::vector<Placement>& all) {
    const auto panel = std::find_if(all.begin(), all.end(), [&](const Placement& p) { return !c.panel.empty() && p.id == c.panel; });
    return size_of(panel == all.end() ? c.params : panel->params);
}

Sized sized(nlohmann::json params, float size) {
    if (!params.contains("head") || params["head"].contains("apart")) return {std::move(params), size, size, {}};
    if (size == 1) return {std::move(params)};
    const auto put = [](nlohmann::json& to, Vec3 v) { to = {v.x, v.y, v.z}; };
    // Where the handle stands on the base.
    const Vec3 foot = params.contains("foot") ? vec3(params["foot"]) : params.contains("pivot") ? vec3(params["pivot"]) : Vec3{};
    const Vec3 shift = foot * (size - 1);
    for (const char* key : {"pivot", "travel", "scale"})
        if (params.contains(key)) put(params[key], vec3(params[key]) * size);
    if (params.contains("gap")) params["gap"] = params["gap"].get<float>() * size;
    if (params.contains("selector")) {
        nlohmann::json& s = params["selector"];
        put(s["center"], vec3(s["center"]) * size);
        s["step"] = s["step"].get<float>() * size;
        for (nlohmann::json& half : s["half"]) half = half.get<float>() * size;
    }
    put(params["grip"]["center"], vec3(params["grip"]["center"]) + shift);
    put(params["head"]["position"], vec3(params["head"]["position"]) + shift);
    return {std::move(params), 1, size, shift};
}

}  // namespace anycockpit
