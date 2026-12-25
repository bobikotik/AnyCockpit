// Pictures of windows and screens of the desktop, taken by Windows itself (Windows.Graphics.Capture).
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/style.h"

namespace anycockpit {

class Renderer;

std::vector<WindowName> open_windows();  // the screens, then every program with a window, by name

class Screens {
public:
    explicit Screens(Renderer& renderer);
    ~Screens();

    struct Shown {
        int picture = 0;       // for Item::picture
        unsigned revision = 0;  // another one: the picture has changed
        float aspect = 1;      // width : height
    };
    // To be called in every frame in which it is wanted; what is not asked for is given up after a while. Without `fresh` the
    // last picture stays. nullopt: there is none (yet).
    std::optional<Shown> show(const std::string& source, float fps, bool fresh);
    float aspect(const std::string& source) const;  // of its last picture, 0: none

private:
    struct Capture;
    struct All;
    std::unique_ptr<All> all_;
    Renderer& renderer_;
};

}  // namespace anycockpit
