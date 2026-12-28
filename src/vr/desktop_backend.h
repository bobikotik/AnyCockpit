// Runs AnyCockpit in a window without a headset: the mouse moves the right hand.
//   mouse: move   wheel: nearer/farther   left button: grip   right button + mouse: turn the wrist   space: trigger
// With a script folder, a fixed sequence of hand movements runs instead, saves pictures there and quits.
#pragma once

#include <memory>
#include <string>

#include "vr/backend.h"

namespace anycockpit {

// Flight: hand movements for tests/profiles/hotas.json. Car: for templates/car.json. Still: no hands, any profile as its pilot
// sees it, in pilot.png (down and ahead), up.png and above.png (a plan: forward is up).
enum class Sequence { Flight, Car, Still };

std::unique_ptr<IVrBackend> make_desktop_backend(Renderer& renderer, const std::filesystem::path& script_folder, Sequence sequence = Sequence::Flight, const std::string& controller = "");

}  // namespace anycockpit
