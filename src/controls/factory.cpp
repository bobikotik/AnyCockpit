#include "controls/behaviors.h"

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

Setting ministick_setting() { return {"ministick", "Thumbstick", 0, 0, 0, {{"axis", "axis"}, {"hat", "hat"}}}; }

const std::vector<Behavior>& behaviors() {
    // Register new behaviours here.
    static const std::vector<Behavior> all{stick_behavior(), lever_behavior(), twin_lever_behavior(), collective_behavior(), mode_lever_behavior(), yoke_behavior(), wheel_behavior(), shifter_behavior(), handbrake_behavior(), handlebar_behavior(),
                                           button_behavior(), switch_behavior(), gear_lever_behavior(), pull_behavior(), rotary_behavior(), slider_behavior(), grid_behavior(), keyboard_behavior(), mfd_behavior(), window_behavior()};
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
