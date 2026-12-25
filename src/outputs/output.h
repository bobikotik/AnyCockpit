// A sink for bound channels. To add one (MIDI, network...), derive from IOutput and list it in make_outputs().
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/haptics.h"

namespace anycockpit {

class IOutput {
public:
    virtual ~IOutput() = default;  // must leave everything released
    virtual std::string scheme() const = 0;  // the part of a target before the first ':'
    // Address -> value, see core/channels.h. Called every frame with all bound addresses.
    virtual void apply(const std::map<std::string, float>& state) = 0;
    virtual void release_all() = 0;
    virtual Rumble rumble() const { return {}; }  // what the game sends back now
};

std::vector<std::unique_ptr<IOutput>> make_outputs();
bool xbox_driver_present();
void emergency_release_keys();  // for crash handlers: keys pressed by SendInput outlive the process

}  // namespace anycockpit
