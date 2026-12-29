#include "controls/behaviors.h"
#include "controls/held.h"

namespace anycockpit {

Pad pad_from_json(const nlohmann::json& o) {
    Pad p;
    p.center = vec3(o.at("center"));
    p.half_x = o.at("half").at(0).get<float>();
    p.half_z = o.at("half").at(1).get<float>();
    return p;
}

Response response_from(const nlohmann::json& params, const std::string& key, Response r) {
    if (const auto all = params.find("response"); all != params.end() && all->contains(key)) {
        const nlohmann::json& own = all->at(key);
        r = {own.value("deadzone", r.deadzone), own.value("curve", r.curve), own.value("gain", r.gain), own.value("out_min", r.out_min)};
    }
    if (!(r.deadzone >= 0 && r.deadzone < 1) || !(r.curve > 0) || !(r.gain > 0) || !(r.out_min >= 0 && r.out_min < 1))
        throw std::runtime_error("response of " + key + ": curve and gain must be positive, deadzone and out_min 0..1");
    return r;
}

Setting ministick_setting() {
    return explained({"ministick", "Thumbstick", 0, 0, 0, {{"axis", "axis"}, {"hat", "hat"}}}, "The thumbstick as an axis, or as a hat with four directions");
}

bool Setting::matters(const nlohmann::json& params) const {
    if (needs_key.empty()) return true;
    const auto v = params.find(needs_key);
    return v != params.end() && (v->is_string() ? v->get<std::string>() : v->dump()) == needs_value;
}

Setting yes_no(const std::string& key, const std::string& name, bool usual) {
    Setting s{key, name, 0, 0, 0, {{"no", false}, {"yes", true}}};
    if (usual) std::swap(s.choices[0], s.choices[1]);
    return s;
}

Setting color_setting() {
    using nlohmann::json;
    return {"color", "Colour", 0, 0, 0, {{"red", json::array({0.6, 0.04, 0.02})}, {"yellow", json::array({0.75, 0.35, 0.02})},
                                         {"green", json::array({0.03, 0.55, 0.1})}, {"blue", json::array({0.03, 0.2, 0.7})}}};
}

Vec3 glowing(Vec3 color) { return color * 1.6f + Vec3{0.12f, 0.12f, 0.12f}; }

const std::vector<Behavior>& behaviors() {
    // Register new behaviours here.
    static const std::vector<Behavior> all{stick_behavior(), lever_behavior(), twin_lever_behavior(), collective_behavior(), mode_lever_behavior(), yoke_behavior(), wheel_behavior(), shifter_behavior(), handbrake_behavior(), handlebar_behavior(),
                                           button_behavior(), switch_behavior(), gear_lever_behavior(), pull_behavior(), rotary_behavior(), slider_behavior(), grid_behavior(), keyboard_behavior(), mfd_behavior(), window_behavior(),
                                           swinging_behavior(), loose_behavior()};
    return all;
}

const std::vector<std::pair<Section, std::string>>& sections() {
    static const std::vector<std::pair<Section, std::string>> all{
        {Section::Sticks, "Joysticks"}, {Section::Throttles, "Throttles"}, {Section::Vehicles, "Car, motorcycle"}, {Section::Buttons, "Buttons, switches"},
        {Section::Dials, "Dials, sliders"}, {Section::Panels, "Panels, keyboards"}, {Section::Trinkets, "Trinkets"}};
    return all;
}

const Behavior& behavior(const std::string& name) {
    static const Behavior none;
    for (const Behavior& b : behaviors())
        if (b.name == name) return b;
    return none;
}

std::unique_ptr<IControl> make_control(const std::string& name, const nlohmann::json& params) {
    const Behavior& b = behavior(name);
    if (!b.make) throw std::runtime_error("unknown behavior '" + name + "'");
    return b.make(params);
}

std::map<std::string, ControlType> usable_control_types(const std::filesystem::path& folder, std::vector<std::string>& problems) {
    auto types = load_control_types(folder, &problems);
    std::erase_if(types, [&](const auto& one) {
        try {
            make_control(one.second.behavior, one.second.params);
            return false;
        } catch (const std::exception& e) {
            problems.push_back("control '" + one.first + "': " + e.what());
            return true;
        }
    });
    return types;
}

}  // namespace anycockpit
