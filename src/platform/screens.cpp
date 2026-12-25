#include "platform/screens.h"

#include <windows.h>
#include <unknwn.h>

#include <d3d11_4.h>
#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>

#include "platform/log.h"
#include "render/renderer.h"

namespace anycockpit {

namespace {

namespace capture = winrt::Windows::Graphics::Capture;
namespace direct3d = winrt::Windows::Graphics::DirectX::Direct3D11;
using Clock = std::chrono::steady_clock;
constexpr auto kLookAgain = std::chrono::seconds(2), kGiveUp = std::chrono::seconds(3);
constexpr auto kPixels = winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized;

std::string program_of(DWORD process) {
    const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!h) return "";
    wchar_t path[1024];
    DWORD size = 1024;
    const bool ok = QueryFullProcessImageNameW(h, 0, path, &size);
    CloseHandle(h);
    if (!ok) return "";
    const auto name = std::filesystem::path(std::wstring(path, size)).filename().u8string();
    return {name.begin(), name.end()};
}

std::string program_of(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    // The windows of apps from the Store stand in a frame of another program.
    if (const HWND inside = FindWindowExW(window, nullptr, L"Windows.UI.Core.CoreWindow", nullptr)) GetWindowThreadProcessId(inside, &process);
    return process == GetCurrentProcessId() ? "" : program_of(process);
}

bool worth_showing(HWND window) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || GetWindowTextLengthW(window) == 0) return false;
    if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return false;
    DWORD cloaked = 0;  // on another desktop, or an app that sleeps
    return FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) || cloaked == 0;
}

std::vector<HWND> windows() {  // the one used last comes first
    std::vector<HWND> all;
    EnumWindows([](HWND window, LPARAM to) -> BOOL {
        if (worth_showing(window)) reinterpret_cast<std::vector<HWND>*>(to)->push_back(window);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&all));
    return all;
}

std::vector<HMONITOR> screens() {  // the main one first
    std::vector<HMONITOR> all;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM to) -> BOOL {
        reinterpret_cast<std::vector<HMONITOR>*>(to)->push_back(monitor);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&all));
    const HMONITOR main = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    std::stable_partition(all.begin(), all.end(), [main](HMONITOR m) { return m == main; });
    return all;
}

bool same(const std::string& a, const std::string& b) { return _stricmp(a.c_str(), b.c_str()) == 0; }

}  // namespace

std::vector<WindowName> open_windows() {
    std::vector<WindowName> all;
    for (size_t i = 0; i < screens().size(); ++i) all.push_back("screen:" + std::to_string(i + 1));
    const auto first = static_cast<std::ptrdiff_t>(all.size());
    for (const HWND window : windows()) {
        const std::string program = program_of(window);
        if (!program.empty() && std::none_of(all.begin(), all.end(), [&](const WindowName& o) { return same(o, program); })) all.push_back(program);
    }
    std::sort(all.begin() + first, all.end(), [](const WindowName& a, const WindowName& b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
    return all;
}

struct Screens::Capture {
    HWND window = nullptr;
    capture::GraphicsCaptureItem item{nullptr};
    capture::Direct3D11CaptureFramePool pool{nullptr};
    capture::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 size{};
    Shown shown;
    bool failed = false;  // to say it once
    Clock::time_point asked, taken, tried;

    void stop() {
        if (session) session.Close();
        if (pool) pool.Close();
        session = nullptr, pool = nullptr, item = nullptr, window = nullptr;
    }
};

struct Screens::All {
    std::map<std::string, Capture> captures;
    direct3d::IDirect3DDevice device{nullptr};

    void start(const std::string& source, Capture& c) {
        const auto interop = winrt::get_activation_factory<capture::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        const auto id = winrt::guid_of<capture::GraphicsCaptureItem>();
        if (source.rfind("screen:", 0) == 0) {
            const auto all = screens();
            const int n = std::atoi(source.c_str() + 7);
            if (n < 1 || n > static_cast<int>(all.size())) return;
            winrt::check_hresult(interop->CreateForMonitor(all[static_cast<size_t>(n - 1)], id, winrt::put_abi(c.item)));
        } else {
            for (const HWND window : windows())
                if (same(program_of(window), source)) {
                    c.window = window;
                    break;
                }
            if (!c.window) return;
            winrt::check_hresult(interop->CreateForWindow(c.window, id, winrt::put_abi(c.item)));
        }
        c.size = c.item.Size();
        c.pool = capture::Direct3D11CaptureFramePool::CreateFreeThreaded(device, kPixels, 2, c.size);
        c.session = c.pool.CreateCaptureSession(c.item);
        try {
            c.session.IsBorderRequired(false);  // the yellow frame on the desktop; Windows 10 insists on it
        } catch (const winrt::hresult_error&) {
        }
        c.session.StartCapture();
        c.failed = false;
        logf("Showing '%s', %d x %d", source.c_str(), c.size.Width, c.size.Height);
    }
};

Screens::Screens(Renderer& renderer) : all_(std::make_unique<All>()), renderer_(renderer) {}

Screens::~Screens() {
    for (auto& [source, c] : all_->captures) {
        try {
            c.stop();
        } catch (const winrt::hresult_error&) {
        }
    }
}

float Screens::aspect(const std::string& source) const {
    const auto c = all_->captures.find(source);
    return c != all_->captures.end() && c->second.shown.picture ? c->second.shown.aspect : 0;
}

std::optional<Screens::Shown> Screens::show(const std::string& source, float fps, bool fresh) {
    const auto now = Clock::now();
    try {
        std::erase_if(all_->captures, [&](auto& one) {
            Capture& c = one.second;
            if (one.first == source || now - c.asked < kGiveUp) return false;
            c.stop();
            if (c.shown.picture) renderer_.drop_picture(c.shown.picture);
            return true;
        });
        if (source.empty()) return std::nullopt;
        Capture& c = all_->captures[source];
        c.asked = now;
        if (c.window && !IsWindow(c.window)) c.stop();
        if (!c.session) {
            if (now - c.tried < kLookAgain) return c.shown.picture ? std::optional(c.shown) : std::nullopt;
            c.tried = now;
            if (!all_->device) {
                winrt::com_ptr<ID3D11Multithread> threads;  // Windows copies into the frames from a thread of its own
                if (SUCCEEDED(renderer_.device()->QueryInterface(IID_PPV_ARGS(threads.put())))) threads->SetMultithreadProtected(TRUE);
                winrt::com_ptr<IDXGIDevice> dxgi;
                winrt::check_hresult(renderer_.device()->QueryInterface(IID_PPV_ARGS(dxgi.put())));
                winrt::com_ptr<::IInspectable> device;
                winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.get(), device.put()));
                all_->device = device.as<direct3d::IDirect3DDevice>();
            }
            all_->start(source, c);
        }
        // The pool has two frames: while none is taken Windows copies nothing.
        if (c.pool && fresh && std::chrono::duration<float>(now - c.taken).count() >= 1 / fps - 0.004f) {
            capture::Direct3D11CaptureFrame frame{nullptr};
            while (const auto next = c.pool.TryGetNextFrame()) {
                if (frame) frame.Close();
                frame = next;
            }
            if (frame) {
                c.taken = now;
                winrt::com_ptr<ID3D11Texture2D> texture;
                const auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
                winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(texture.put())));
                const auto size = frame.ContentSize();
                D3D11_TEXTURE2D_DESC whole{};
                texture->GetDesc(&whole);
                const unsigned width = std::min(static_cast<unsigned>(std::max(size.Width, 0)), whole.Width), height = std::min(static_cast<unsigned>(std::max(size.Height, 0)), whole.Height);
                if (width && height && renderer_.update_picture(c.shown.picture, texture.get(), width, height))
                    ++c.shown.revision, c.shown.aspect = static_cast<float>(width) / static_cast<float>(height);
                frame.Close();
                if (size != c.size && size.Width > 0 && size.Height > 0) c.pool.Recreate(all_->device, kPixels, 2, c.size = size);
            }
        }
        return c.shown.picture ? std::optional(c.shown) : std::nullopt;
    } catch (const winrt::hresult_error& e) {
        Capture& c = all_->captures[source];
        if (!std::exchange(c.failed, true)) logf("'%s' cannot be shown: %s", source.c_str(), winrt::to_string(e.message()).c_str());
        c.session = nullptr, c.pool = nullptr, c.item = nullptr, c.window = nullptr;
        return c.shown.picture ? std::optional(c.shown) : std::nullopt;
    }
}

}  // namespace anycockpit
