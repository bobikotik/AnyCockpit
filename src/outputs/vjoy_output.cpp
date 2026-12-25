// Addresses: "<device>:axis:<X|Y|Z|RX|RY|RZ|SL0|SL1>" and "<device>:button:<n>".
#include <cstdlib>
#include <optional>

#include "platform/log.h"
#include "outputs/make.h"
#include "outputs/vjoy.h"

namespace anycockpit {

namespace {

struct Address {
    unsigned device = 0;
    std::optional<Axis> axis;
    int button = 0;
};

std::optional<Address> parse(const std::string& text) {
    static const std::map<std::string, Axis> kAxes{{"X", Axis::X}, {"Y", Axis::Y}, {"Z", Axis::Z}, {"RX", Axis::RX},
                                                   {"RY", Axis::RY}, {"RZ", Axis::RZ}, {"SL0", Axis::Slider0}, {"SL1", Axis::Slider1}};
    const size_t a = text.find(':'), b = a == std::string::npos ? a : text.find(':', a + 1);
    if (b == std::string::npos) return std::nullopt;
    Address r;
    r.device = static_cast<unsigned>(std::atoi(text.substr(0, a).c_str()));
    const std::string kind = text.substr(a + 1, b - a - 1), name = text.substr(b + 1);
    if (r.device < 1 || r.device > 16) return std::nullopt;
    if (kind == "axis") {
        const auto it = kAxes.find(name);
        if (it == kAxes.end()) return std::nullopt;
        r.axis = it->second;
    } else if (kind == "button") {
        r.button = std::atoi(name.c_str());
        if (r.button < 1 || r.button > 128) return std::nullopt;
    } else {
        return std::nullopt;
    }
    return r;
}

class VJoyOutput final : public IOutput {
public:
    std::string scheme() const override { return "vjoy"; }

    void apply(const std::map<std::string, float>& state) override {
        for (const auto& [text, value] : state) {
            Slot& s = slot(text);
            if (!s.device || s.last == value) continue;
            s.last = value;
            if (s.address.axis) s.device->set_axis(*s.address.axis, value);
            else s.device->set_button(s.address.button, value > 0.5f);
        }
    }

    // Buttons up, centring axes to the middle; the next apply() restores what is still held, such as the throttle.
    void release_all() override {
        for (auto& [text, s] : slots_) {
            if (s.device && !s.address.axis) s.device->set_button(s.address.button, false);
            s.last = kUnknown;
        }
    }

private:
    static constexpr float kUnknown = -100;
    struct Slot {
        Address address;
        VJoyDevice* device = nullptr;
        float last = kUnknown;
    };

    Slot& slot(const std::string& text) {
        const auto [it, added] = slots_.try_emplace(text);
        Slot& s = it->second;
        if (!added) return s;
        const auto address = parse(text);
        if (!address) {
            logf("vJoy: bad target 'vjoy:%s'", text.c_str());
            return s;
        }
        s.address = *address;
        VJoyDevice* device = open(address->device);
        if (!device) return s;
        const bool exists = address->axis ? device->has_axis(*address->axis) : address->button <= device->button_count();
        if (exists) s.device = device;
        else logf("vJoy device %u has no '%s'. Run tools\\setup_vjoy.ps1", address->device, text.c_str());
        return s;
    }

    VJoyDevice* open(unsigned id) {
        const auto [it, added] = devices_.try_emplace(id);
        if (added) {
            std::string error;
            it->second = VJoyDevice::open(id, error);
            if (it->second) logf("vJoy device %u: %d buttons", id, it->second->button_count());
            else logf("%s", error.c_str());
        }
        return it->second.get();
    }

    std::map<unsigned, std::unique_ptr<VJoyDevice>> devices_;
    std::map<std::string, Slot> slots_;
};

}  // namespace

std::unique_ptr<IOutput> make_vjoy_output() { return std::make_unique<VJoyOutput>(); }

}  // namespace anycockpit
