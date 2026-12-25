// A virtual Xbox 360 controller through the ViGEmBus driver, for games that ignore joysticks.
// Addresses: "<pad 1..4>:axis:<LX|LY|RX|RY|LT|RT>" and
// "<pad>:button:<A|B|X|Y|LB|RB|LS|RS|START|BACK|UP|DOWN|LEFT|RIGHT>". LX, RX: + right. LY, RY: + up.
// The triggers take the whole -1..1 range: -1 is released, 1 is fully pressed.
#include <windows.h>

#include <initguid.h>
#include <setupapi.h>
#include <winioctl.h>

#include <ViGEm/Client.h>
#include <ViGEm/km/BusShared.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>

#include "platform/log.h"
#include "outputs/make.h"

namespace anycockpit {

namespace {

// The motors as the game set them last. Not in XboxOutput: the library calls from a thread of its own that may outlive it.
std::atomic<unsigned> g_motors{0};  // heavy << 8 | light
std::atomic<ULONGLONG> g_motors_at{0};
constexpr ULONGLONG kForgetMs = 10000;  // a game that was closed or crashed never turns them off

void CALLBACK on_vibration(PVIGEM_CLIENT, PVIGEM_TARGET, UCHAR heavy, UCHAR light, UCHAR, LPVOID) {
    g_motors_at = GetTickCount64();
    g_motors = static_cast<unsigned>(heavy) << 8 | light;
}

class XboxOutput final : public IOutput {
public:
    ~XboxOutput() override {
        for (auto& [id, pad] : pads_) {
            if (!pad.target) continue;
            vigem_target_remove(client_, pad.target);
            vigem_target_free(pad.target);
        }
        if (client_) {
            vigem_disconnect(client_);
            vigem_free(client_);
        }
        g_motors = 0;
    }
    std::string scheme() const override { return "xbox"; }

    void apply(const std::map<std::string, float>& state) override {
        std::map<int, XUSB_REPORT> reports;
        for (const auto& [address, value] : state) {
            const size_t a = address.find(':');
            const int id = std::atoi(address.c_str());
            if (a == std::string::npos || id < 1 || id > 4 || !put(reports[id], address.substr(a + 1), value))
                if (warned_.try_emplace(address, true).second) logf("Xbox: bad target 'xbox:%s'", address.c_str());
        }
        for (const auto& [id, report] : reports) send(id, report);
    }

    void release_all() override {
        for (const auto& [id, pad] : pads_) send(id, {});
    }

    Rumble rumble() const override {
        const unsigned motors = g_motors;
        if (motors == 0 || GetTickCount64() - g_motors_at > kForgetMs) return {};
        return {static_cast<float>(motors >> 8) / 255, static_cast<float>(motors & 0xFF) / 255};
    }

private:
    struct Pad {
        PVIGEM_TARGET target = nullptr;
        XUSB_REPORT last{};
    };

    static bool put(XUSB_REPORT& r, const std::string& control, float value) {
        static const std::map<std::string, USHORT> kButtons{
            {"A", XUSB_GAMEPAD_A}, {"B", XUSB_GAMEPAD_B}, {"X", XUSB_GAMEPAD_X}, {"Y", XUSB_GAMEPAD_Y},
            {"LB", XUSB_GAMEPAD_LEFT_SHOULDER}, {"RB", XUSB_GAMEPAD_RIGHT_SHOULDER}, {"LS", XUSB_GAMEPAD_LEFT_THUMB},
            {"RS", XUSB_GAMEPAD_RIGHT_THUMB}, {"START", XUSB_GAMEPAD_START}, {"BACK", XUSB_GAMEPAD_BACK},
            {"UP", XUSB_GAMEPAD_DPAD_UP}, {"DOWN", XUSB_GAMEPAD_DPAD_DOWN}, {"LEFT", XUSB_GAMEPAD_DPAD_LEFT},
            {"RIGHT", XUSB_GAMEPAD_DPAD_RIGHT}};
        if (control.rfind("button:", 0) == 0) {
            const auto it = kButtons.find(control.substr(7));
            if (it == kButtons.end()) return false;
            if (value > 0.5f) r.wButtons |= it->second;
            return true;
        }
        const float v = std::clamp(value, -1.0f, 1.0f);
        const auto stick = static_cast<SHORT>(std::lround(v * 32767));
        const auto trigger = static_cast<BYTE>(std::lround((v + 1) * 127.5f));
        if (control == "axis:LX") r.sThumbLX = stick;
        else if (control == "axis:LY") r.sThumbLY = stick;
        else if (control == "axis:RX") r.sThumbRX = stick;
        else if (control == "axis:RY") r.sThumbRY = stick;
        else if (control == "axis:LT") r.bLeftTrigger = trigger;
        else if (control == "axis:RT") r.bRightTrigger = trigger;
        else return false;
        return true;
    }

    void send(int id, const XUSB_REPORT& report) {
        const auto [it, added] = pads_.try_emplace(id);
        Pad& pad = it->second;
        if (added) pad.target = plug_in(id);
        if (!pad.target || (!added && memcmp(&pad.last, &report, sizeof report) == 0)) return;
        // Fails until Windows has finished installing the new device; `last` is kept so that it is sent again.
        if (VIGEM_SUCCESS(vigem_target_x360_update(client_, pad.target, report))) pad.last = report;
        else std::memset(&pad.last, 0xFF, sizeof pad.last);
    }

    PVIGEM_TARGET plug_in(int id) {
        if (!client_) {
            client_ = vigem_alloc();
            const auto e = client_ ? vigem_connect(client_) : VIGEM_ERROR_BUS_NOT_FOUND;
            if (!VIGEM_SUCCESS(e)) {
                logf("Xbox: the ViGEmBus driver is not available (0x%08X). https://github.com/nefarius/ViGEmBus/releases", e);
                if (client_) vigem_free(client_);
                client_ = nullptr;
                return nullptr;
            }
        }
        const PVIGEM_TARGET target = vigem_target_x360_alloc();
        const auto e = vigem_target_add(client_, target);
        if (!VIGEM_SUCCESS(e)) {
            logf("Xbox: controller %d could not be connected (0x%08X)", id, e);
            vigem_target_free(target);
            return nullptr;
        }
        logf("Xbox controller %d connected", id);
        if (const auto n = vigem_target_x360_register_notification(client_, target, on_vibration, nullptr); !VIGEM_SUCCESS(n)) logf("Xbox: no vibration from the game (0x%08X)", n);
        return target;
    }

    PVIGEM_CLIENT client_ = nullptr;
    std::map<int, Pad> pads_;
    std::map<std::string, bool> warned_;
};

}  // namespace

bool xbox_driver_present() {
    // Not by connecting: vigem_disconnect() right after vigem_connect() can wait forever.
    const HDEVINFO devices = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_BUSENUM_VIGEM, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE) return false;
    SP_DEVICE_INTERFACE_DATA found{};
    found.cbSize = sizeof found;
    const bool present = SetupDiEnumDeviceInterfaces(devices, nullptr, &GUID_DEVINTERFACE_BUSENUM_VIGEM, 0, &found) != 0;
    SetupDiDestroyDeviceInfoList(devices);
    return present;
}

std::unique_ptr<IOutput> make_xbox_output() { return std::make_unique<XboxOutput>(); }

}  // namespace anycockpit
