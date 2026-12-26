// The setting "size" of a control: 0.6 to 1.3 of the model. What is pressed or turned changes as a whole. A control with the
// head of the controller keeps its handle, or its buttons would not be under the fingers any more: only the base changes and
// the way the handle goes over it; a wheel or a handlebar changes as a whole. What stands on a panel has the size of the panel.
#pragma once

#include "core/config.h"

namespace anycockpit {

constexpr float kSmallest = 0.6f, kLargest = 1.3f;

float size_of(const nlohmann::json& params);  // 1 without the setting; throws
float size_of(const Placement& control, const std::vector<Placement>& all);  // that of its panel, if it stands on one

struct Sized {
    nlohmann::json params;  // for make_control()
    float whole = 1;  // of everything
    float base = 1;   // of the parts that do not move, when the handle stays as it is
    Vec3 shift;       // of the handle, so that it still stands on the base
};
Sized sized(nlohmann::json params, float size);  // `params`: of the type, with those of the player over them

}  // namespace anycockpit
