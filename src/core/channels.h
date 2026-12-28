// Named values between controls and outputs, e.g. "stick.x". Controls and outputs know nothing about each other.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace anycockpit {

enum class ChannelKind {
    Axis,    // -1..1, rests at 0
    Slider,  // 0..1
    Button,  // 0 or 1
};

struct Channel {
    ChannelKind kind = ChannelKind::Button;
    float value = 0;
};
using Channels = std::map<std::string, Channel>;

// Target: "<output>:<address>", e.g. "vjoy:1:axis:X", "vjoy:1:button:5", "key:LCtrl+G".
struct Binding {
    std::string channel, target;
    bool invert = false;
    // 0: the whole channel. +1 / -1: only the half above / below the middle, e.g. to split a throttle into the two
    // triggers of a gamepad, or a twist into two buttons. An axis then goes from -1 at the middle to 1 at the end.
    int part = 0;
    // Only while this channel is on, e.g. "kind.pos_2": what a switch does then depends on where another one stands.
    std::string when = {};
    bool operator==(const Binding&) const = default;
};

// Per output, address -> value. Addresses containing "axis:" get -1..1, all others 0 or 1.
using OutputState = std::map<std::string, std::map<std::string, float>>;

// Every bound target is always present, so an output can tell "released" from "not bound".
// If several channels share a target, a button is pressed when any of them is; an axis takes the largest deflection, or
// the largest value if they rest at its low end, as those of the triggers of a gamepad do.
OutputState route(const std::vector<Binding>& bindings, const Channels& channels);

// A quick tap may be over before a game that runs slowly has looked. So a button stays down for a moment at least.
class Taps {
public:
    void hold(OutputState& state, float dt);
    void reset() { left_.clear(); }

private:
    std::map<std::string, float> left_;  // "output:address" -> seconds
};

}  // namespace anycockpit
