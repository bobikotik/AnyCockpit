#include "core/channels.h"

#include <algorithm>
#include <cmath>

namespace anycockpit {

namespace {
constexpr float kHalfPressed = 0.3f;  // deflection at which half of an axis presses a button
constexpr float kTap = 0.06f;         // seconds: two pictures of a game at 36 a second
}

OutputState route(const std::vector<Binding>& bindings, const Channels& channels) {
    OutputState out;
    for (const Binding& b : bindings) {
        const size_t colon = b.target.find(':');
        if (colon == std::string::npos) continue;
        const std::string address = b.target.substr(colon + 1);
        const bool axis = address.find("axis:") != std::string::npos;

        const auto gate = b.when.empty() ? channels.end() : channels.find(b.when);
        const bool closed = !b.when.empty() && (gate == channels.end() || gate->second.value <= 0.5f);
        const auto it = closed ? channels.end() : channels.find(b.channel);  // then as if it were not there: released, at rest
        const Channel c = it == channels.end() ? Channel{} : it->second;
        float v = 0;
        const bool from_low = (b.part != 0 || c.kind != ChannelKind::Axis) && !b.invert;
        if (b.part != 0 && it != channels.end()) {
            const float centred = c.kind == ChannelKind::Axis ? c.value : c.value * 2 - 1;
            const float half = std::clamp(centred * static_cast<float>(b.part), 0.0f, 1.0f);
            v = axis ? half * 2 - 1 : half > kHalfPressed ? 1.0f : 0.0f;
        } else if (axis) {
            v = std::clamp(c.kind == ChannelKind::Axis ? c.value : c.value * 2 - 1, -1.0f, 1.0f);
            if (it == channels.end()) v = 0;
            if (b.invert) v = -v;
        } else {
            v = (c.value > 0.5f) != b.invert && it != channels.end() ? 1.0f : 0.0f;
        }
        const auto [slot, added] = out[b.target.substr(0, colon)].try_emplace(address, v);
        if (!added && (axis && !from_low ? std::fabs(v) > std::fabs(slot->second) : v > slot->second)) slot->second = v;
    }
    return out;
}

void Taps::hold(OutputState& state, float dt) {
    for (auto& [output, addresses] : state)
        for (auto& [address, value] : addresses) {
            if (address.find("axis:") != std::string::npos || address.find(',') != std::string::npos) continue;  // keys in a row take their own time
            const std::string name = output + ":" + address;
            const auto it = left_.find(name);
            if (value > 0.5f) {
                if (it == left_.end()) left_[name] = kTap;
                else it->second -= dt;
            } else if (it != left_.end()) {
                if ((it->second -= dt) > 0) value = 1;
                else left_.erase(it);
            }
        }
}

}  // namespace anycockpit
