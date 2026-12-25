// Constructors of the built-in outputs, for make_outputs().
#pragma once

#include "outputs/output.h"

namespace anycockpit {

std::unique_ptr<IOutput> make_vjoy_output();
std::unique_ptr<IOutput> make_keyboard_output();
std::unique_ptr<IOutput> make_xbox_output();

}  // namespace anycockpit
