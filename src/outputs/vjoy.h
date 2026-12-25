// One vJoy device through vJoyInterface.dll, loaded at run time so AnyCockpit also starts without the driver.
#pragma once

#include <memory>
#include <string>

namespace anycockpit {

enum class Axis : unsigned { X = 0x30, Y, Z, RX, RY, RZ, Slider0, Slider1 };

enum class DriverState { Missing, NotRunning, NotConfigured, Busy, Ready };
DriverState vjoy_state();  // of devices 1 and 2

class VJoyDevice {
public:
    // Returns null and fills `error` when the driver or the device is unavailable.
    static std::unique_ptr<VJoyDevice> open(unsigned id, std::string& error);
    ~VJoyDevice();
    VJoyDevice(const VJoyDevice&) = delete;
    VJoyDevice& operator=(const VJoyDevice&) = delete;

    bool has_axis(Axis axis) const;
    int button_count() const;
    bool set_axis(Axis axis, float value);     // -1..1
    bool set_button(int number, bool pressed);  // 1-based

private:
    explicit VJoyDevice(unsigned id) : id_(id) {}
    unsigned id_;
};

}  // namespace anycockpit
