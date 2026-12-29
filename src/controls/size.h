// The setting "size" of a control: 0.6 to 2 of the model, with a handle for the hand to 1.3. What is pressed or turned changes as a whole. A control with the
// head of the controller keeps its handle, or its buttons would not be under the fingers any more: only the base changes and
// the way the handle goes over it; a wheel or a handlebar changes as a whole. What stands on a panel has the size of the panel.
#pragma once

#include "core/config.h"

namespace anycockpit {

constexpr float kSmallest = 0.6f, kLargest = 2.0f, kLargestHeld = 1.3f;
constexpr float kFlat = 0.1f, kHighest = 1.5f, kShortBase = 0.5f, kLongBase = 1.5f;  // "base_height" and "base_length", of the usual
constexpr float kNarrowest = 0.2f, kWidest = 1.6f;  // metres, of a window

float size_of(const nlohmann::json& params);  // 1 without the setting; throws
float size_of(const Placement& control, const std::vector<Placement>& all);  // that of its panel, if it stands on one

// How far "size" may go; `type`: the settings of the type. What has a width of its own, a window, goes as far as that does.
struct SizeRange { float low, high; };
SizeRange size_range(const nlohmann::json& params, const nlohmann::json& type);
void resize(nlohmann::json& params, const nlohmann::json& type, float size);  // sets it, or that width

struct Sized {
    nlohmann::json params;  // for make_control()
    float whole = 1;  // of everything
    Vec3 base{1, 1, 1};  // of the parts that do not move, when the handle stays as it is
    Vec3 shift;       // of the handle, so that it still stands on the base
};
// The base under a handle can also be lower, down to flat, and that of a throttle longer: then its way is too.
bool has_height(const nlohmann::json& type);
bool has_length(const nlohmann::json& type);
Sized sized(nlohmann::json params, float size);  // `params`: of the type, with those of the player over them

}  // namespace anycockpit
