#include "core/feel.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace anycockpit {

Attitude attitude(const Pose& pose) {
    constexpr float kDeg = 57.29577951308232f;
    const float fx = -pose.m[0][2], fy = -pose.m[1][2], fz = -pose.m[2][2];
    Attitude a;
    a.elevation = std::asin(std::clamp(fy, -1.0f, 1.0f)) * kDeg;
    a.heading = std::atan2(fx, -fz) * kDeg;
    a.bank = std::atan2(-pose.m[1][0], pose.m[1][1]) * kDeg;
    return a;
}

Attitude wrist_since_grab(const Pose& at_grab, const Pose& now) { return attitude(inverse(at_grab) * now); }

Attitude handle_since_grab(const Pose& at_grab, const Pose& now) {
    constexpr float kDeg = 57.29577951308232f;
    Pose from = at_grab, to = now;
    from.p = to.p = {};
    const Pose turn = to * inverse(from);
    const Vec3 up = turn.rotate({0, 1, 0});
    Attitude a;
    a.bank = std::asin(std::clamp(up.x, -1.0f, 1.0f)) * kDeg;
    a.elevation = std::atan2(up.z, up.y) * kDeg;
    const Pose twist = inverse(rotation({1, 0, 0}, a.elevation) * rotation({0, 0, 1}, -a.bank)) * turn;
    a.heading = -std::atan2(twist.m[0][2], twist.m[2][2]) * kDeg;
    return a;
}

float shape(float value, float deadzone, float exponent) {
    const float mag = std::clamp((std::fabs(value) - deadzone) / (1.0f - deadzone), 0.0f, 1.0f);
    return mag <= 0.0f ? 0.0f : std::copysign(std::pow(mag, exponent), value);
}

float Response::apply(float v) const {
    const float mag = std::min(std::fabs(shape(v, deadzone, curve)) * gain, 1.0f);
    return mag <= 0 ? 0.0f : std::copysign(out_min + (1 - out_min) * mag, v);
}

bool GripLatch::update(bool valid, float grip) {
    if (!valid) {
        held_ = false;
        armed_ = false;
    } else if (grip <= kGripOff) {
        held_ = false;
        armed_ = true;
    } else if (grip >= kGripOn && armed_) {
        held_ = true;
    }
    return held_;
}

Notches::Notches(std::vector<float> marks) : marks_(std::move(marks)), armed_(marks_.size(), true) {}

void Notches::reset(float value) {
    has_last_ = true;
    last_ = value;
    for (size_t i = 0; i < marks_.size(); ++i) armed_[i] = std::fabs(value - marks_[i]) > kNotchRearm;
}

std::vector<float> Notches::update(float value) {
    std::vector<float> hits;
    const float last = has_last_ ? last_ : value;
    const float lo = std::min(last, value), hi = std::max(last, value);
    for (size_t i = 0; i < marks_.size(); ++i) {
        const float mark = marks_[i];
        if (armed_[i] && lo <= mark && mark <= hi) {
            hits.push_back(mark);
            armed_[i] = false;
        } else if (std::fabs(value - mark) > kNotchRearm) {
            armed_[i] = true;
        }
    }
    has_last_ = true;
    last_ = value;
    return hits;
}

}  // namespace anycockpit
