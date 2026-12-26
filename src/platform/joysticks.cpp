#define DIRECTINPUT_VERSION 0x0800
#include "platform/joysticks.h"

#include <windows.h>

#include <dinput.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>

#include "platform/log.h"

namespace anycockpit {

namespace {

using Microsoft::WRL::ComPtr;

constexpr auto kAskEvery = std::chrono::milliseconds(8), kSearchEvery = std::chrono::milliseconds(3000);
constexpr DWORD kVJoy = 0xBEAD1234, kXbox = 0x028E045E;  // product and vendor; the second is what ViGEm shows to games
constexpr LONG kFull = 10000;

struct Open {
    RealDevice state;
    ComPtr<IDirectInputDevice8W> device;
};

std::string utf8(const wchar_t* s) {
    char text[MAX_PATH * 4] = {};
    WideCharToMultiByte(CP_UTF8, 0, s, -1, text, sizeof text - 1, nullptr, nullptr);
    return text;
}

std::string text_of(const GUID& id) {
    wchar_t text[40] = {};
    StringFromGUID2(id, text, 40);
    return utf8(text);
}

void look(IDirectInput8W& input, HWND window, std::vector<Open>& open) {
    std::vector<DIDEVICEINSTANCEW> all;
    input.EnumDevices(DI8DEVCLASS_GAMECTRL, [](const DIDEVICEINSTANCEW* d, void* to) -> BOOL {
        static_cast<std::vector<DIDEVICEINSTANCEW>*>(to)->push_back(*d);
        return DIENUM_CONTINUE;
    }, &all, DIEDFL_ATTACHEDONLY);
    for (const DIDEVICEINSTANCEW& d : all) {
        if (d.guidProduct.Data1 == kVJoy || d.guidProduct.Data1 == kXbox) continue;
        const std::string id = text_of(d.guidInstance);
        if (std::any_of(open.begin(), open.end(), [&](const Open& o) { return o.state.id == id; })) continue;
        Open o;
        o.state.id = id, o.state.name = utf8(d.tszProductName);
        DIPROPRANGE range{{sizeof(DIPROPRANGE), sizeof(DIPROPHEADER), 0, DIPH_DEVICE}, -kFull, kFull};
        if (FAILED(input.CreateDevice(d.guidInstance, &o.device, nullptr)) || FAILED(o.device->SetDataFormat(&c_dfDIJoystick2)) ||
            FAILED(o.device->SetCooperativeLevel(window, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND)) || FAILED(o.device->SetProperty(DIPROP_RANGE, &range.diph)))
            continue;
        logf("Real joystick: %s", o.state.name.c_str());
        open.push_back(std::move(o));
    }
}

bool ask(Open& o) {
    DIJOYSTATE2 s{};
    HRESULT done = o.device->Poll();
    if (FAILED(done)) {
        if (FAILED(o.device->Acquire())) return false;
        o.device->Poll();
    }
    if (FAILED(o.device->GetDeviceState(sizeof s, &s))) return false;
    const LONG axes[] = {s.lX, s.lY, s.lZ, s.lRx, s.lRy, s.lRz, s.rglSlider[0], s.rglSlider[1]};
    for (size_t i = 0; i < o.state.axes.size(); ++i) o.state.axes[i] = static_cast<float>(axes[i]) / kFull;
    for (size_t i = 0; i < o.state.buttons.size(); ++i) o.state.buttons[i] = (s.rgbButtons[i] & 0x80) != 0;
    return true;
}

}  // namespace

Joysticks::Joysticks() : thread_([this] { run(); }) {}

Joysticks::~Joysticks() {
    quit_ = true;
    thread_.join();
}

std::vector<RealDevice> Joysticks::now() const {
    const std::lock_guard lock(mutex_);
    return now_;
}

void Joysticks::run() {
    ComPtr<IDirectInput8W> input;
    // DirectInput wants a window. This one is seen by nobody and gets no messages that others wait for.
    const HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window || FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(input.GetAddressOf()), nullptr))) {
        logf("Real joysticks cannot be read");
        if (window) DestroyWindow(window);
        return;
    }
    {
        std::vector<Open> open;
        auto looked = std::chrono::steady_clock::now();
        look(*input.Get(), window, open);
        while (!quit_) {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
            if (search_ && std::chrono::steady_clock::now() - looked > kSearchEvery) {
                look(*input.Get(), window, open);
                looked = std::chrono::steady_clock::now();
            }
            std::erase_if(open, [](Open& o) {
                if (ask(o)) return false;
                logf("Real joystick lost: %s", o.state.name.c_str());
                return true;
            });
            std::vector<RealDevice> all;
            for (const Open& o : open) all.push_back(o.state);
            {
                const std::lock_guard lock(mutex_);
                now_ = std::move(all);
            }
            std::this_thread::sleep_for(kAskEvery);
        }
    }
    input.Reset();
    DestroyWindow(window);
}

}  // namespace anycockpit
