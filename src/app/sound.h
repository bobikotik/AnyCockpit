// Plays clicks on the default audio device. Without one it stays silent.
#pragma once

#include <map>
#include <memory>

#include "core/haptics.h"

namespace anycockpit {

class Sound {
public:
    explicit Sound(float volume);  // 0: off
    ~Sound();
    void set_volume(float volume);
    void play(int hand, const Haptic& event);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;  // opened with the first volume above 0
    bool failed_ = false;
};

}  // namespace anycockpit
