#include "outputs/vjoy.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace anycockpit {

namespace {

struct Api {
    BOOL(__cdecl* vJoyEnabled)() = nullptr;
    int(__cdecl* GetVJDStatus)(UINT) = nullptr;
    BOOL(__cdecl* AcquireVJD)(UINT) = nullptr;
    void(__cdecl* RelinquishVJD)(UINT) = nullptr;
    BOOL(__cdecl* ResetVJD)(UINT) = nullptr;
    BOOL(__cdecl* SetAxis)(LONG, UINT, UINT) = nullptr;
    BOOL(__cdecl* SetBtn)(BOOL, UINT, UCHAR) = nullptr;
    BOOL(__cdecl* GetVJDAxisExist)(UINT, UINT) = nullptr;
    int(__cdecl* GetVJDButtonNumber)(UINT) = nullptr;
    bool loaded = false;
};

Api load() {
    Api api;
    wchar_t root[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"ProgramFiles", root, MAX_PATH);
    if (!n || n >= MAX_PATH) return api;
    const HMODULE dll = LoadLibraryW((std::wstring(root) + L"\\vJoy\\x64\\vJoyInterface.dll").c_str());
    if (!dll) return api;
    bool ok = true;
    const auto get = [&](auto& fn, const char* name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
        ok = ok && fn;
    };
    get(api.vJoyEnabled, "vJoyEnabled");
    get(api.GetVJDStatus, "GetVJDStatus");
    get(api.AcquireVJD, "AcquireVJD");
    get(api.RelinquishVJD, "RelinquishVJD");
    get(api.ResetVJD, "ResetVJD");
    get(api.SetAxis, "SetAxis");
    get(api.SetBtn, "SetBtn");
    get(api.GetVJDAxisExist, "GetVJDAxisExist");
    get(api.GetVJDButtonNumber, "GetVJDButtonNumber");
    api.loaded = ok;
    return api;
}

const Api& api() {
    static Api instance;
    if (!instance.loaded) instance = load();  // the driver may be installed while AnyCockpit runs
    return instance;
}

std::recursive_mutex g_mutex;  // the state of the driver is asked for on another thread than the axes are set

constexpr float kAxisMax = 32768.0f;

}  // namespace

DriverState vjoy_state() {
    const std::lock_guard lock(g_mutex);
    if (!api().loaded) return DriverState::Missing;
    if (!api().vJoyEnabled()) return DriverState::NotRunning;
    bool busy = false;
    for (const UINT id : {1u, 2u}) {
        const int status = api().GetVJDStatus(id);  // 0 ours, 1 free, 2 another program, 3 not there
        if (status > 2 || status < 0) return DriverState::NotConfigured;
        busy = busy || status == 2;
    }
    return busy ? DriverState::Busy : DriverState::Ready;
}

std::unique_ptr<VJoyDevice> VJoyDevice::open(unsigned id, std::string& error) {
    const std::lock_guard lock(g_mutex);
    if (!api().loaded) {
        error = "vJoy is not installed (vJoyInterface.dll not found)";
        return nullptr;
    }
    if (!api().vJoyEnabled()) {
        error = "vJoy is installed but its driver is not running";
        return nullptr;
    }
    static const char* const kStatus[] = {"already owned", "free", "busy in another program", "not configured", "unknown"};
    const int status = api().GetVJDStatus(id);
    if (status > 1 || status < 0 || !api().AcquireVJD(id)) {
        error = "vJoy device " + std::to_string(id) + " unavailable: " + kStatus[status >= 0 && status < 4 ? status : 4];
        return nullptr;
    }
    api().ResetVJD(id);
    std::unique_ptr<VJoyDevice> device(new VJoyDevice(id));
    // The driver resets axes to the minimum; a game would see unused ones as fully deflected.
    for (unsigned a = static_cast<unsigned>(Axis::X); a <= static_cast<unsigned>(Axis::Slider1); ++a)
        if (device->has_axis(static_cast<Axis>(a))) device->set_axis(static_cast<Axis>(a), 0);
    return device;
}

VJoyDevice::~VJoyDevice() {
    const std::lock_guard lock(g_mutex);
    api().ResetVJD(id_);
    api().RelinquishVJD(id_);
}

bool VJoyDevice::has_axis(Axis axis) const {
    const std::lock_guard lock(g_mutex);
    return api().GetVJDAxisExist(id_, static_cast<UINT>(axis)) != 0;
}

int VJoyDevice::button_count() const {
    const std::lock_guard lock(g_mutex);
    return api().GetVJDButtonNumber(id_);
}

bool VJoyDevice::set_axis(Axis axis, float value) {
    const std::lock_guard lock(g_mutex);
    const float unit = (std::clamp(value, -1.0f, 1.0f) + 1.0f) * 0.5f;
    return api().SetAxis(1 + std::lround(unit * (kAxisMax - 1)), id_, static_cast<UINT>(axis)) != 0;
}

bool VJoyDevice::set_button(int number, bool pressed) {
    const std::lock_guard lock(g_mutex);
    return api().SetBtn(pressed, id_, static_cast<UCHAR>(number)) != 0;
}

}  // namespace anycockpit
