// Several key presses one after the other for one signal: "Home, PageUp, PageUp". No Windows here, so it can be tested.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/keys.h"

namespace anycockpit {

// "LShift+1, 3" is two steps, a chord without a comma is one. Empty optional if any name is unknown.
std::optional<std::vector<std::vector<Key>>> parse_steps(const std::string& text);

class StepPlayer {
public:
    // Address -> value of the addresses with several steps. A sequence starts when its signal comes on and then runs to
    // its end; they wait for one another. One that is on when it is first seen does not start: a switch standing at a
    // mark when the profile loads must not type anything.
    // If one signal goes off in the same frame in which another comes on, a switch was turned on past it: the rest of the first is dropped.
    void update(const std::map<std::string, float>& signals, float dt);
    const std::vector<Key>& down() const { return keys_; }  // the step pressed now
    void reset();

private:
    struct Playing {
        std::string address;
        size_t step = 0;
    };
    std::map<std::string, std::vector<std::vector<Key>>> parsed_;
    std::map<std::string, bool> on_;
    std::vector<Playing> queue_;
    std::vector<Key> keys_;
    float press_left_ = 0, pause_left_ = 0;
};

}  // namespace anycockpit
