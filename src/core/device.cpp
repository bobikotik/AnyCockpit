#include "core/device.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/feel.h"

namespace anycockpit {

using nlohmann::json;

namespace {
constexpr float kMoved = 0.5f;  // a quarter of the way from end to end
constexpr float kJump = 0.3f;   // in one frame: not a hand, but the first true value of a device that has just been opened
}

const std::array<const char*, RealDevice::kAxes> kDeviceAxes{"X", "Y", "Z", "RX", "RY", "RZ", "SL0", "SL1"};

std::string Source::name() const { return axis >= 0 ? kDeviceAxes[static_cast<size_t>(axis)] : std::to_string(button + 1); }

json to_json(const Source& s) {
    json j{{"device", s.device}, {"id", s.id}};
    if (s.axis >= 0) j["axis"] = s.name();
    else j["button"] = s.button + 1;
    if (s.invert) j["invert"] = true;
    return j;
}

json seat_to_json(const Pose& seat) {
    const auto rounded = [](float v) { return std::round(v * 1e4) / 1e4; };
    return {rounded(seat.p.x), rounded(seat.p.y), rounded(seat.p.z), rounded(-attitude(seat).heading)};
}

Follow follow_from(const json& params) {
    Follow f;
    if (!params.contains("follows")) return f;
    for (const auto& [key, j] : params["follows"].items()) {
        if (key == "travel") {
            f.travel = j.get<float>();
            if (!(f.travel >= 0.1f && f.travel <= 1)) throw std::runtime_error("follows: travel must be 0.1..1");
            continue;
        }
        if (key == "seat") {
            f.seat = rotation({0, 1, 0}, j.at(3).get<float>());
            f.seat->p = {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()};
            continue;
        }
        Source s{j.at("device").get<std::string>(), j.value("id", "")};
        s.invert = j.value("invert", false);
        if (j.contains("axis")) {
            const auto found = std::find(kDeviceAxes.begin(), kDeviceAxes.end(), j["axis"].get<std::string>());
            if (found == kDeviceAxes.end()) throw std::runtime_error("follows: there is no axis " + j["axis"].dump());
            s.axis = static_cast<int>(found - kDeviceAxes.begin());
        } else {
            s.button = j.at("button").get<int>() - 1;
            if (s.button < 0 || s.button >= RealDevice::kButtons) throw std::runtime_error("follows: buttons are 1..128");
        }
        f.sources[key] = std::move(s);
    }
    return f;
}

const RealDevice* find_device(const std::vector<RealDevice>& devices, const Source& s) {
    for (const RealDevice& d : devices)
        if (d.id == s.id) return &d;
    for (const RealDevice& d : devices)  // a profile from another computer
        if (d.name == s.device) return &d;
    return nullptr;
}

std::optional<float> read(const std::vector<RealDevice>& devices, const Source& s) {
    const RealDevice* d = find_device(devices, s);
    if (!d) return std::nullopt;
    if (s.axis >= 0) return d->axes[static_cast<size_t>(s.axis)] * (s.invert ? -1.0f : 1.0f);
    return d->buttons[static_cast<size_t>(s.button)] != s.invert ? 1.0f : 0.0f;
}

std::optional<Source> Search::update(const std::vector<RealDevice>& devices) {
    std::optional<Source> found;
    float furthest = kMoved;
    for (const RealDevice& d : devices) {
        const auto [at, fresh] = seen_.try_emplace(d.id, Seen{d, d});
        if (fresh) continue;
        Seen& s = at->second;
        if (button_) {
            for (int b = 0; b < RealDevice::kButtons && !found; ++b)
                if (d.buttons[b] && !s.last.buttons[b]) found = Source{d.name, d.id, -1, b};
        } else {
            for (size_t a = 0; a < d.axes.size(); ++a) {
                if (std::fabs(d.axes[a] - s.last.axes[a]) > kJump) s.start.axes[a] = d.axes[a];
                const float way = d.axes[a] - s.start.axes[a];
                if (std::fabs(way) < furthest) continue;
                furthest = std::fabs(way);
                found = Source{d.name, d.id, static_cast<int>(a), -1, way < 0};
            }
        }
        s.last = d;
    }
    return found;
}

}  // namespace anycockpit
