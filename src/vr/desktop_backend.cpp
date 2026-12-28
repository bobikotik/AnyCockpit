#include "vr/desktop_backend.h"

#include <windows.h>

#include <dxgi1_2.h>

#include <algorithm>
#include <functional>
#include <optional>

#include "core/hand.h"
#include "platform/log.h"
#include "render/capture.h"

namespace anycockpit {

namespace {

using Microsoft::WRL::ComPtr;

const Vec3 kX{1, 0, 0}, kY{0, 1, 0}, kZ{0, 0, 1};

class DesktopBackend final : public IVrBackend {
public:
    DesktopBackend(Renderer& renderer, std::filesystem::path folder, Sequence sequence, const std::string& controller)
        : renderer_(renderer), folder_(std::move(folder)), sequence_(sequence) {
        head_ = translation({0, 1.2f, 0});
        for (int i = 0; i < 2; ++i) {
            hands_[i].tracked = hands_[i].valid = true;
            hands_[i].controller = controller;
            place(i, {i ? 0.12f : -0.12f, 0.85f, -0.3f}, {});
        }
        if (!folder_.empty()) return;
        WNDCLASSW c{};
        c.lpfnWndProc = [](HWND w, UINT m, WPARAM wp, LPARAM lp) -> LRESULT {
            auto* self = reinterpret_cast<DesktopBackend*>(GetWindowLongPtrW(w, GWLP_USERDATA));
            if (m == WM_CLOSE && self) return self->quit_ = true, 0;
            if (m == WM_MOUSEWHEEL && self) self->depth_ += GET_WHEEL_DELTA_WPARAM(wp) / 120.0f * 0.01f;
            return DefWindowProcW(w, m, wp, lp);
        };
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpszClassName = L"AnyCockpit";
        c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32515));
        RegisterClassW(&c);
        const LONG side = std::min<LONG>(static_cast<LONG>(renderer.size()), GetSystemMetrics(SM_CYSCREEN) * 8 / 10);
        RECT r{0, 0, side, side};
        const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
        AdjustWindowRect(&r, style, FALSE);
        window_ = CreateWindowW(c.lpszClassName, L"AnyCockpit", style | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                                r.bottom - r.top, nullptr, nullptr, c.hInstance, nullptr);
        SetWindowLongPtrW(window_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        renderer.device()->QueryInterface(IID_PPV_ARGS(&dxgi));
        dxgi->GetAdapter(&adapter);
        adapter->GetParent(IID_PPV_ARGS(&factory));
        DXGI_SWAP_CHAIN_DESC1 d{};
        d.Width = d.Height = renderer.size();  // stretched to the window
        d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.BufferCount = 2;
        d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        if (FAILED(factory->CreateSwapChainForHwnd(renderer.device(), window_, &d, nullptr, nullptr, &swapchain_)))
            logf("Desktop window: no swap chain");
    }
    ~DesktopBackend() override {
        if (window_) DestroyWindow(window_);
    }

    bool next_frame() override {
        const bool more = step();
        for (int i = 0; i < 2; ++i) {
            HandInput& h = hands_[i];
            h.bones.clear();
            open_hand(h.bones, rest_[i], inverse(h.device).rotate(h.aim.rotate({0, 0, -1})), h.grip);
            if (!h.bones.empty()) h.aim.p = h.device.apply(h.bones[bone::kIndexTip].p);
        }
        return more;
    }
    bool step() {
        if (!folder_.empty()) return sequence_ == Sequence::Still ? still() : sequence_ == Sequence::Car ? drive() : script();
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        mouse();
        return !quit_;
    }
    bool head_valid() const override { return true; }
    const Pose& head() const override { return head_; }
    const HandInput& hand(int which) const override { return hands_[which]; }
    void pulse(int hand, const Haptic& h) override {
        logf("Haptic %s: %.0f ms %.0f Hz %.2f", hand ? "right" : "left", h.seconds * 1000, h.hz, h.strength);
    }
    void capture_input(int, bool) override {}
    float display_hz() const override { return 60; }

    void present(Renderer& renderer, const std::vector<ScenePanel>& panels) override {
        if (target_ < 0) target_ = renderer.add_target();
        // Looking down at the controls from above and behind the seat.
        PanelView view;
        view.camera = translation({0, 1.45f, 0.35f}) * rotation(kX, -40);
        view.fov = {-0.7f, 0.7f, -0.7f, 0.7f};
        if (close_up_ >= 0) {  // of a grip, as its pilot sees it
            view.camera = translation({close_up_ == kRight ? 0.31f : -0.31f, 1.15f, -0.22f}) * rotation(kX, -47);
            view.fov = {-0.36f, 0.36f, -0.36f, 0.36f};
            if (sequence_ == Sequence::Car) view.camera = translation({0.3f, 1.02f, -0.12f}) * rotation(kX, -52);  // of the gear lever
            if (close_up_ == 2) view.camera = translation({-0.05f, 0.87f, -0.46f}) * rotation(kY, -90);  // the right grip from the left
        }
        if (camera_) view = *camera_;
        // Picture over picture, as SteamVR does it.
        std::vector<const ScenePanel*> order;
        for (const auto& p : panels) order.push_back(&p);
        std::stable_sort(order.begin(), order.end(), [](const ScenePanel* a, const ScenePanel* b) { return a->layer < b->layer; });
        renderer.begin_frame();
        renderer.begin_target(target_, {0.10f, 0.13f, 0.17f, 1});
        for (const ScenePanel* p : order) {
            renderer.next_layer();
            renderer.draw_eye(0, view, p->items, p->hiding);
        }
        renderer.end_target();
        renderer.end_frame();
        if (!shot_.empty()) {
            save_picture(renderer.device(), renderer.texture(target_), (folder_ / shot_).string(), renderer.size());
            shot_.clear();
        }
        if (!swapchain_) return;
        ComPtr<ID3D11Texture2D> back;
        swapchain_->GetBuffer(0, IID_PPV_ARGS(&back));
        ComPtr<ID3D11DeviceContext> context;
        renderer.device()->GetImmediateContext(&context);
        const D3D11_BOX box{0, 0, 0, renderer.size(), renderer.size(), 1};
        context->CopySubresourceRegion(back.Get(), 0, 0, 0, 0, renderer.texture(target_), 0, &box);
        swapchain_->Present(1, 0);
    }

private:
    // The palm sits 10 cm behind the model origin, as on Quest controllers.
    void place(int hand, Vec3 palm, const Pose& turn) {
        hands_[hand].pose = turn;
        hands_[hand].pose.p = palm;
        hands_[hand].device = hands_[hand].pose * translation({0, 0, -0.1f});
        hands_[hand].aim = hands_[hand].device;  // along the fingers of the model, as on real controllers
        hands_[hand].fingertip = hands_[hand].device.apply({0, -0.02f, -0.02f});
    }

    void mouse() {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(window_, &p);
        const bool active = GetForegroundWindow() == window_;
        const auto down = [&](int key) { return active && GetAsyncKeyState(key) < 0; };
        RECT r;
        GetClientRect(window_, &r);
        const float x = static_cast<float>(p.x) / r.right * 2 - 1, y = 1 - static_cast<float>(p.y) / r.bottom * 2;
        if (down(VK_RBUTTON)) {
            turn_ = rotation(kX, -(y - last_y_) * 90) * rotation(kZ, -(x - last_x_) * 90);
        } else {
            turn_ = {};
            last_x_ = x;
            last_y_ = y;
        }
        HandInput& h = hands_[kRight];
        place(kRight, {last_x_ * 0.6f, 0.78f + depth_, -0.35f - last_y_ * 0.5f}, turn_);
        h.grip = down(VK_LBUTTON) ? 1.0f : 0.0f;
        h.trigger = down(VK_SPACE) ? 1.0f : 0.0f;
    }

    // Times in frames of 1/60 s. Positions match templates/hotas.json.
    bool script() {
        const Vec3 stick{0.31f, 0.855f, -0.46f}, throttle{-0.31f, 0.865f, -0.355f};
        HandInput &l = hands_[kLeft], &r = hands_[kRight];
        const int f = frame_++;
        const auto shot = [&](int at, const char* name) {
            if (f == at) shot_ = name;
        };
        close_up_ = -1;
        const auto close = [&](int at, int hand, const char* name) {
            if (f == at) close_up_ = hand, shot_ = name;
        };
        const float go = std::clamp((f - 60) / 30.0f, 0.0f, 1.0f);
        Pose wrist;
        if (f >= 60) wrist = rotation(kX, 20 * go) * rotation(kZ, -20 * go);
        place(kRight, stick, wrist);
        place(kLeft, throttle + Vec3{0, 0, -0.12f * go}, {});
        if (f >= 150) {  // twist only, the controller tilted 45 degrees as in a real hand
            wrist = rotation(kY, -30 * std::clamp((f - 170) / 30.0f, 0.0f, 1.0f)) * rotation(kX, 45);
            place(kRight, stick, wrist);
        }
        if (f >= 240) {  // free hands: the right one points at button1 and pulls the trigger, the left one touches switch1
            const Pose tilt = rotation(kX, 40), button = translation({0.06f, 0.86f, -0.68f}) * tilt,
                       toggle = translation({-0.12f, 0.86f, -0.68f}) * tilt;
            Vec3 tip = {0.2f, 1.0f, -0.25f};
            for (int i = 0; i < 5; ++i) {  // the tip moves as the hand turns
                const Vec3 d = button.apply({0, 0.015f, 0}) - tip;
                place(kRight, {0.2f, 1.0f, -0.25f}, rotation(kY, std::atan2(-d.x, -d.z) * kDegreesPerRadian) * rotation(kX, std::asin(d.y / length(d)) * kDegreesPerRadian));
                if (!r.bones.empty()) tip = r.device.apply(r.bones[bone::kIndexTip].p);
            }
            camera_.reset();
            if (f == 252 || f == 253) {  // the finger and the ray, from the left and from the eyes
                camera_ = PanelView{};
                camera_->camera = translation(tip) * (f == 252 ? rotation(kY, -90) : rotation(kX, -45)) * translation({0, 0, 0.45f});
                camera_->fov = {-0.36f, 0.36f, -0.36f, 0.36f};
            }
            place(kLeft, toggle.apply({0, 0.05f, 0.1f}), {});
            l.fingertip = toggle.apply({0, f < 260 ? 0.04f : 0.02f, 0});
        }
        if (f >= 280) place(kLeft, {-0.05f, 1.0f, -0.32f}, rotation(kX, 45) * rotation(kZ, 80));  // the wrist turned to the face
        l.grip = r.grip = (f >= 20 && f < 150) || (f >= 160 && f < 235) ? 1.0f : 0.0f;
        r.stick_x = f >= 110 && f < 140 ? 1.0f : 0.0f;
        l.stick_y = f >= 120 && f < 145 ? 1.0f : 0.0f;
        r.trigger = (f >= 100 && f < 150) || (f >= 260 && f < 275) ? 1.0f : 0.0f;
        r.lower = f >= 115 && f < 145;
        l.upper = f >= 115 && f < 145;
        if (f < 16) {
            place(kRight, {0.05f, 0.95f, -0.25f}, {});
            place(kLeft, {-0.05f, 0.95f, -0.25f}, {});
        }
        shot(5, "1-free.bmp");
        shot(40, "2-held.bmp");
        close(12, kLeft, "close-1-left.bmp");
        close(13, kRight, "close-1-right.bmp");
        close(14, 2, "close-1-side.bmp");
        close(43, 2, "close-2-side.bmp");
        close(105, 2, "close-3-side.bmp");
        close(41, kLeft, "close-2-left.bmp");
        close(42, kRight, "close-2-right.bmp");
        close(130, kLeft, "close-3-left.bmp");
        close(131, kRight, "close-3-right.bmp");
        shot(120, "3-deflected.bmp");
        shot(155, "4-released.bmp");
        shot(165, "5-centre.bmp");
        shot(230, "6-twisted.bmp");
        shot(250, "7-pointing.bmp");
        shot(252, "7-finger-left.bmp");
        shot(253, "7-finger.bmp");
        shot(265, "8-pressed.bmp");
        if (f >= 315) {  // the right hand takes the lever of switch1 and flips it, then back
            const Pose toggle = translation({-0.12f, 0.86f, -0.68f}) * rotation(kX, 40);
            const float down = f < 345 ? 0.0f : 0.02f * std::clamp((f - 345) / 10.0f, 0.0f, 1.0f);
            place(kLeft, {-0.3f, 0.9f, -0.2f}, {});
            const Vec3 tip = toggle.apply({0.02f, 0.06f, 0.01f + down});
            place(kRight, tip + Vec3{0.02f, 0.02f, 0.1f}, rotation(kX, -15) * rotation(kZ, -10));
            r.fingertip = tip;
            r.trigger = f >= 322 && f < 380 ? 1.0f : 0.0f;
            camera_.reset();
            if (f >= 316) {
                camera_ = PanelView{};
                // Close to the lever: from the left, from the eyes, and from the front.
                const int view = (f - 336) % 3;
                const Vec3 lever = toggle.apply({0, 0.036f, 0});
                camera_->camera = translation(lever) * (view == 0 ? rotation(kY, -80) * rotation(kX, -15) : view == 1 ? rotation(kX, -50) : rotation(kY, 180) * rotation(kX, -35)) * translation({0, 0, 0.3f});
                camera_->fov = {-0.33f, 0.33f, -0.33f, 0.33f};
            }
        }
        if (f >= 400) {  // the backs of both hands, then the palms
            const bool backs = f < 410;
            for (const int hand : {kLeft, kRight})
                place(hand, {hand == kRight ? 0.085f : -0.085f, 1.3f, -0.4f}, rotation(kX, 45) * rotation(kZ, (hand == kRight ? 1.0f : -1.0f) * (backs ? 80.0f : -80.0f)));
            r.trigger = 0;
            camera_ = PanelView{};
            camera_->camera = translation({0, 1.55f, -0.17f}) * rotation(kX, -47);
            camera_->fov = {-0.5f, 0.5f, -0.5f, 0.5f};
        }
        shot(405, "12-backs.bmp");
        shot(415, "12-palms.bmp");
        shot(310, "9-wrist.bmp");
        shot(319, "10-lever-near.bmp");
        shot(336, "10-lever-left.bmp");
        shot(337, "10-lever-taken.bmp");
        shot(338, "10-lever-front.bmp");
        shot(370, "11-lever-moved.bmp");
        Sleep(16);
        return f < 418;
    }

    bool still() {
        for (HandInput& h : hands_) {
            const std::string controller = h.controller;
            h = {};
            h.controller = controller;
        }
        struct View { const char* name; Pose camera; float half; };
        const View views[] = {{"pilot.png", head_ * rotation(kX, -32), 1.0f}, {"up.png", head_ * rotation(kX, 25), 1.0f},
                              {"above.png", translation({0, 2.4f, -0.35f}) * rotation(kX, -90), 0.42f}};
        const int f = frame_++, n = f / 5;  // some frames each, to let the brightness settle
        if (n >= 3) return false;
        camera_ = PanelView{};
        camera_->camera = views[n].camera;
        camera_->fov = {-views[n].half, views[n].half, -views[n].half, views[n].half};
        if (f % 5 == 4) shot_ = views[n].name;
        return true;
    }

    // The same for templates/car.json: one hand on the wheel, then both, turning it to the right; then the second gear.
    bool drive() {
        const int f = frame_++;
        const Pose rim = translation({0, 0.85f, -0.45f}) * rotation(kX, -20);
        const float turn = f < 60 ? 0 : 70 * std::clamp((f - 60) / 40.0f, 0.0f, 1.0f);
        const auto on_rim = [&](int hand, float degrees) {
            const Pose at = rim * rotation(kZ, degrees);
            place(hand, at.apply({0.165f, 0, 0}), at * rotation(kZ, hand ? 0.0f : 180.0f) * rotation(kX, 65));
        };
        const auto shot = [&](int at, const char* name) {
            if (f == at) shot_ = name;
        };
        on_rim(kLeft, 165 - turn);
        if (f >= 235) place(kLeft, {-0.25f, 0.95f, -0.2f}, {});
        if (f < 45) place(kRight, {0.25f, 0.95f, -0.2f}, {});
        else on_rim(kRight, 15 - turn);
        hands_[kLeft].grip = f >= 15 && f < 130 ? 1.0f : 0.0f;
        hands_[kRight].grip = f >= 50 && f < 130 ? 1.0f : 0.0f;
        if (f >= 140) {  // to the left, pull
            const float left = 0.04f * std::clamp((f - 160) / 15.0f, 0.0f, 1.0f), back = 0.06f * std::clamp((f - 180) / 15.0f, 0.0f, 1.0f);
            place(kLeft, {-0.25f, 0.95f, -0.2f}, {});
            place(kRight, {0.28f - left, 0.765f, -0.4f + back}, rotation(kX, 30));
            hands_[kRight].grip = f >= 150 && f < 230 ? 1.0f : 0.0f;
            if (f >= 235) place(kRight, {0.55f, 1.0f, -0.1f}, {});
        }
        if (f < 10) place(kLeft, {-0.25f, 0.95f, -0.2f}, {});
        shot(8, "1-free.bmp");
        shot(40, "2-one-hand.bmp");
        shot(58, "3-both.bmp");
        shot(110, "4-turned.bmp");
        const auto close = [&](int at, const char* name) {
            close_up_ = f == at ? kRight : close_up_;
            shot(at, name);
        };
        close_up_ = -1;
        close(146, "5-neutral.bmp");
        close(215, "6-second-gear.bmp");
        close(280, "7-in-gear.bmp");
        Sleep(16);
        return f < 285;
    }

    Renderer& renderer_;
    std::filesystem::path folder_;
    Sequence sequence_;
    std::optional<PanelView> camera_;
    std::string shot_;
    HWND window_ = nullptr;
    ComPtr<IDXGISwapChain1> swapchain_;
    Pose head_, turn_;
    HandInput hands_[2];
    float depth_ = 0, last_x_ = 0, last_y_ = 0;
    int target_ = -1, frame_ = 0, close_up_ = -1;
    bool quit_ = false;
};

}  // namespace

std::unique_ptr<IVrBackend> make_desktop_backend(Renderer& renderer, const std::filesystem::path& folder, Sequence sequence, const std::string& controller) {
    return std::make_unique<DesktopBackend>(renderer, folder, sequence, controller);
}

}  // namespace anycockpit
