// The real joysticks, read beside the game without taking them from it (DirectInput). They are looked for and asked on a thread
// of their own: looking for them can take long.
#pragma once

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "core/device.h"

namespace anycockpit {

class Joysticks {
public:
    Joysticks();
    ~Joysticks();
    Joysticks(const Joysticks&) = delete;
    Joysticks& operator=(const Joysticks&) = delete;

    void search(bool on) { search_ = on; }  // for new ones too, now and then; otherwise only once at the start
    std::vector<RealDevice> now() const;  // without the virtual ones: those would go round in a circle

private:
    void run();

    mutable std::mutex mutex_;
    std::vector<RealDevice> now_;
    std::atomic<bool> quit_ = false, search_ = false;
    std::thread thread_;  // last: it uses the rest
};

}  // namespace anycockpit
