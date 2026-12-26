// Real joysticks and throttles, and what a control of the cockpit repeats of them. The game reads the real ones itself.
#pragma once

#include <nlohmann/json.hpp>

#include <array>
#include <bitset>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/math.h"

namespace anycockpit {

// One of them now, as Windows gives it.
struct RealDevice {
    static constexpr int kAxes = 8, kButtons = 128;
    std::string id, name;  // the id tells two of the same name apart, but only on this computer
    std::array<float, kAxes> axes{};  // -1..1
    std::bitset<kButtons> buttons;
};
extern const std::array<const char*, RealDevice::kAxes> kDeviceAxes;  // the names, as in games

// An axis or a button of a real device.
struct Source {
    std::string device, id;  // RealDevice::name and id
    int axis = -1, button = -1;  // one of them, from 0
    bool invert = false;
    std::string name() const;  // "X", "3"
    bool operator==(const Source&) const = default;
};
nlohmann::json to_json(const Source& source);

// "follows" in the params of a control: what of it follows what. The keys are those of IControl::followers().
struct Follow {
    std::map<std::string, Source> sources;
    std::optional<Pose> seat;  // the pose of the control is relative to this one, in the room, instead of the present one: the real joystick stands still
    float travel = 1;  // share of the way of a lever, if the real one goes less far
};
nlohmann::json seat_to_json(const Pose& seat);
Follow follow_from(const nlohmann::json& params);  // throws std::runtime_error

const RealDevice* find_device(const std::vector<RealDevice>& devices, const Source& source);  // nullptr: not connected
std::optional<float> read(const std::vector<RealDevice>& devices, const Source& source);  // an axis -1..1, a button 0 or 1

// Finds out which axis or button the player moves.
class Search {
public:
    explicit Search(bool button) : button_(button) {}
    // Every frame. An axis that went down comes back inverted: the player was asked to move it up.
    std::optional<Source> update(const std::vector<RealDevice>& devices);

private:
    struct Seen { RealDevice start, last; };
    bool button_;
    std::map<std::string, Seen> seen_;  // by id
};

}  // namespace anycockpit
