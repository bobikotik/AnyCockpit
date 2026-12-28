#include "vr/openvr_backend.h"

#include <windows.h>

#include <algorithm>

#include "core/hand.h"
#include "platform/log.h"

namespace anycockpit {

namespace {
constexpr auto kSpace = vr::TrackingUniverseStanding;
constexpr int kInactiveFrames = 6;
constexpr int kSortOrder = 10;
const Pose kUsualPalm = translation({0, 0.003f, 0.097f}) * rotation({1, 0, 0}, 5);  // the "handgrip" of most controllers
constexpr const char* kSide[2] = {"left", "right"};

std::string utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

Pose from_bone(const vr::VRBoneTransform_t& b) {
    const float x = b.orientation.x, y = b.orientation.y, z = b.orientation.z, w = b.orientation.w;
    Pose p;
    p.m[0][0] = 1 - 2 * (y * y + z * z), p.m[0][1] = 2 * (x * y - z * w), p.m[0][2] = 2 * (x * z + y * w);
    p.m[1][0] = 2 * (x * y + z * w), p.m[1][1] = 1 - 2 * (x * x + z * z), p.m[1][2] = 2 * (y * z - x * w);
    p.m[2][0] = 2 * (x * z - y * w), p.m[2][1] = 2 * (y * z + x * w), p.m[2][2] = 1 - 2 * (x * x + y * y);
    p.p = {b.position.v[0], b.position.v[1], b.position.v[2]};
    return p;
}
}  // namespace

vr::HmdMatrix34_t OpenVrBackend::to_vr(const Pose& pose) {
    vr::HmdMatrix34_t r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = pose.m[i][j];
    r.m[0][3] = pose.p.x;
    r.m[1][3] = pose.p.y;
    r.m[2][3] = pose.p.z;
    return r;
}

Pose OpenVrBackend::from_vr(const vr::HmdMatrix34_t& m) {
    Pose r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = m.m[i][j];
    r.p = {m.m[0][3], m.m[1][3], m.m[2][3]};
    return r;
}

OpenVrBackend::~OpenVrBackend() {
    if (system_) vr::VR_Shutdown();
}

bool OpenVrBackend::init(const std::wstring& manifest_path, std::string& error) {
    vr::EVRInitError failure = vr::VRInitError_None;
    system_ = vr::VR_Init(&failure, vr::VRApplication_Overlay);
    if (failure != vr::VRInitError_None) {
        error = vr::VR_GetVRInitErrorAsEnglishDescription(failure);
        system_ = nullptr;
        return false;
    }
    const auto property = [&](vr::ETrackedDeviceProperty p) {
        char text[vr::k_unMaxPropertyStringSize] = {};
        system_->GetStringTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd, p, text, sizeof text);
        return std::string(text);
    };
    hz_ = system_->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd, vr::Prop_DisplayFrequency_Float);
    if (hz_ < 30) hz_ = 90;
    for (int eye = 0; eye < 2; ++eye) {
        float left, right, top, bottom;
        system_->GetProjectionRaw(static_cast<vr::EVREye>(eye), &left, &right, &top, &bottom);
        // Room for a quick turn of the head until the next picture is there.
        const auto wider = [](float edge) { return std::tan(std::min(std::atan(std::fabs(edge)) + 0.17f, 1.5f)); };
        const float high = wider(std::max(std::fabs(top), std::fabs(bottom)));
        view_[eye] = {-wider(left), wider(right), -high, high};
    }
    vsync_to_photons_ =
        system_->GetFloatTrackedDeviceProperty(vr::k_unTrackedDeviceIndex_Hmd, vr::Prop_SecondsFromVsyncToPhotons_Float);
    uint32_t w = 0, h = 0;
    system_->GetRecommendedRenderTargetSize(&w, &h);
    logf("SteamVR %s, headset '%s', %.0f Hz, vsync-to-photons %.1f ms, render size %ux%u", system_->GetRuntimeVersion(),
         property(vr::Prop_ModelNumber_String).c_str(), hz_, vsync_to_photons_ * 1000, w, h);

    return init_input(manifest_path, error);
}

bool OpenVrBackend::init_input(const std::wstring& manifest_path, std::string& error) {
    auto* input = vr::VRInput();
    const auto e = input->SetActionManifestPath(utf8(manifest_path).c_str());
    if (e != vr::VRInputError_None) {
        error = "input manifest rejected, error " + std::to_string(static_cast<int>(e));
        return false;
    }
    input->GetActionSetHandle("/actions/main", &set_);
    for (int i = 0; i < 2; ++i) {
        const auto get = [&](const char* direction, const char* name, vr::VRActionHandle_t& handle) {
            const std::string path = std::string("/actions/main/") + direction + "/" + name + "_" + kSide[i];
            input->GetActionHandle(path.c_str(), &handle);
        };
        get("in", "pose", actions_[i].pose);
        get("in", "aim", actions_[i].aim);
        get("in", "grip", actions_[i].grip);
        get("in", "trigger", actions_[i].trigger);
        get("in", "stick", actions_[i].stick);
        get("in", "stick_click", actions_[i].click);
        get("in", "lower", actions_[i].lower);
        get("in", "upper", actions_[i].upper);
        get("in", "thumbrest", actions_[i].thumbrest);
        get("in", "skeleton", actions_[i].skeleton);
        get("out", "haptic", actions_[i].haptic);
        input->GetInputSourceHandle((std::string("/user/hand/") + kSide[i]).c_str(), &sources_[i]);
    }
    return true;
}

bool OpenVrBackend::next_frame() {
    vr::VREvent_t event;
    while (system_->PollNextEvent(&event, sizeof event)) {
        if (event.eventType == vr::VREvent_Quit) {
            return false;  // the caller disconnects at once
        }
    }
    const auto sync = vr::VROverlay()->WaitFrameSync(static_cast<uint32_t>(2000.0f / hz_));
    if (sync == vr::VROverlayError_None || sync == vr::VROverlayError_TimedOut) {
        lost_frames_ = 0;
    } else {  // returns at once if SteamVR has crashed
        Sleep(10);
        if (++lost_frames_ > 200) return logf("SteamVR does not answer"), false;
    }

    // We render during this display interval and are composited in the next one.
    float since_vsync = 0;
    system_->GetTimeSinceLastVsync(&since_vsync, nullptr);
    const float predicted = 2.0f / hz_ - since_vsync + vsync_to_photons_;

    system_->GetDeviceToAbsoluteTrackingPose(kSpace, predicted, poses_, vr::k_unMaxTrackedDeviceCount);
    const auto& head = poses_[vr::k_unTrackedDeviceIndex_Hmd];
    head_valid_ = head.bPoseIsValid;
    if (head_valid_) head_ = from_vr(head.mDeviceToAbsoluteTracking);
    read_hands(predicted);
    return true;
}

void OpenVrBackend::read_hands(float predicted) {
    auto* input = vr::VRInput();
    vr::VRActiveActionSet_t active[2]{};
    for (int i = 0; i < 2; ++i) {
        active[i].ulActionSet = set_;
        active[i].ulRestrictedToDevice = sources_[i];
        // While a hand holds a control, its buttons are hidden from the game. SteamVR honours this only with the
        // experimental overlay input setting in its developer section.
        active[i].nPriority = capture_[i] ? vr::k_nActionSetOverlayGlobalPriorityMin : 0;
    }
    const auto e = input->UpdateActionState(active, sizeof active[0], 2);
    if (e != last_input_error_) {
        last_input_error_ = e;
        if (e != vr::VRInputError_None) logf("SteamVR input: error %d", static_cast<int>(e));
    }
    for (int i = 0; i < 2; ++i) {
        const Actions& a = actions_[i];
        HandInput h;
        vr::InputPoseActionData_t pose{};
        input->GetPoseActionDataRelativeToNow(a.pose, kSpace, predicted, &pose, sizeof pose, vr::k_ulInvalidInputValueHandle);
        const auto analog = [&](vr::VRActionHandle_t handle) {
            vr::InputAnalogActionData_t d{};
            input->GetAnalogActionData(handle, &d, sizeof d, vr::k_ulInvalidInputValueHandle);
            return d;
        };
        const auto digital = [&](vr::VRActionHandle_t handle) {
            vr::InputDigitalActionData_t d{};
            input->GetDigitalActionData(handle, &d, sizeof d, vr::k_ulInvalidInputValueHandle);
            return d.bActive && d.bState;
        };
        const auto grip = analog(a.grip);
        h.valid = pose.bActive && pose.pose.bPoseIsValid && grip.bActive;
        const bool no_palm = !pose.bActive && grip.bActive;  // the driver of this controller does not name one
        if (no_palm) {
            h.index = system_->GetTrackedDeviceIndexForControllerRole(i ? vr::TrackedControllerRole_RightHand : vr::TrackedControllerRole_LeftHand);
            h.valid = h.index < vr::k_unMaxTrackedDeviceCount && poses_[h.index].bPoseIsValid;
        } else if (h.valid) {
            vr::InputOriginInfo_t origin{};
            h.valid = input->GetOriginTrackedDeviceInfo(pose.activeOrigin, &origin, sizeof origin) == vr::VRInputError_None &&
                      origin.trackedDeviceIndex < vr::k_unMaxTrackedDeviceCount &&
                      poses_[origin.trackedDeviceIndex].bPoseIsValid;
            h.index = origin.trackedDeviceIndex;
        }
        if (h.valid) {
            h.device = from_vr(poses_[h.index].mDeviceToAbsoluteTracking);
            char type[64] = {};
            system_->GetStringTrackedDeviceProperty(h.index, vr::Prop_ControllerType_String, type, sizeof type);
            h.controller = type;
            if (const auto own = palms_.find(h.controller); own != palms_.end() || no_palm) {
                Pose palm = own != palms_.end() ? own->second : kUsualPalm;
                if (i == kLeft) palm.p.x = -palm.p.x;
                h.pose = h.device * palm;
            } else {
                h.pose = from_vr(pose.pose.mDeviceToAbsoluteTracking);
            }
            h.grip = grip.x;
            h.trigger = analog(a.trigger).x;
            const auto stick = analog(a.stick);
            h.stick_x = stick.x;
            h.stick_y = stick.y;
            h.stick_click = digital(a.click);
            h.lower = digital(a.lower);
            h.upper = digital(a.upper);
            h.thumbrest = digital(a.thumbrest);
            static bool seen[2] = {};
            if (h.thumbrest && !std::exchange(seen[i], true)) detailf("%s thumbrest: touched for the first time", i ? "Right" : "Left");
            h.bare = h.controller == "vd_hand_controller" || h.controller == "svl_hand_interaction_augmented";
            vr::VRBoneTransform_t bones[31];
            if (input->GetSkeletalBoneData(a.skeleton, vr::VRSkeletalTransformSpace_Model,
                                           h.bare ? vr::VRSkeletalMotionRange_WithoutController : vr::VRSkeletalMotionRange_WithController,
                                           bones, 31) == vr::VRInputError_None)
                for (const auto& b : bones) h.bones.push_back(from_bone(b));
            vr::InputPoseActionData_t aim{};
            input->GetPoseActionDataRelativeToNow(a.aim, kSpace, predicted, &aim, sizeof aim, vr::k_ulInvalidInputValueHandle);
            h.aim = aim.bActive && aim.pose.bPoseIsValid ? from_vr(aim.pose.mDeviceToAbsoluteTracking) : h.device;
            if (h.bare && !h.bones.empty()) {
                const BareHand::Input in = bare_[i].read(h.bones, i == kRight, h.trigger);
                h.pose = h.device * in.palm;
                h.grip = in.grip;
                h.trigger = in.trigger;
            } else if (!h.bare) {
                open_hand(h.bones, rest_[i], inverse(h.device).rotate(h.aim.rotate({0, 0, -1})), h.grip);
            }
            if (h.bare != hands_[i].bare) logf("%s hand: %s", i ? "Right" : "Left", h.bare ? "without a controller" : "with a controller");
            h.fingertip = h.device.apply(h.bones.empty() ? Vec3{0, -0.02f, -0.02f} : h.bones[bone::kIndexTip].p);
            h.aim.p = h.fingertip;
        }
        if (!h.valid) {
            h.index = system_->GetTrackedDeviceIndexForControllerRole(i ? vr::TrackedControllerRole_RightHand
                                                                        : vr::TrackedControllerRole_LeftHand);
            if (h.index < vr::k_unMaxTrackedDeviceCount && poses_[h.index].bPoseIsValid) {
                h.tracked = true;
                h.device = from_vr(poses_[h.index].mDeviceToAbsoluteTracking);
            }
            // Changing the input priority at a grab or release makes SteamVR report "inactive" for a frame or two.
            // Carry on with the last input at the present position of the controller.
            const HandInput& last = hands_[i];
            h.bare = last.bare;
            h.controller = last.controller;
            if (h.tracked && last.valid && last.index == h.index && ++inactive_frames_[i] <= kInactiveFrames) {
                const Pose device = h.device;
                h = last;
                const Pose moved = device * inverse(last.device);
                h.pose = moved * last.pose;
                h.aim = moved * last.aim;
                h.fingertip = moved.apply(last.fingertip);
                h.device = device;
            }
        } else {
            inactive_frames_[i] = 0;
            h.tracked = true;
        }
        hands_[i] = h;
    }
}

Pose OpenVrBackend::eye_pose(int eye) const {
    return head_ * from_vr(system_->GetEyeToHeadTransform(static_cast<vr::EVREye>(eye)));
}

int OpenVrBackend::adapter_index() const {
    int32_t index = -1;
    system_->GetDXGIOutputInfo(&index);
    return index;
}

std::string OpenVrBackend::game() const {
    const uint32_t id = vr::VRApplications() ? vr::VRApplications()->GetCurrentSceneProcessId() : 0;
    if (!id) return "";
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!process) return "";
    wchar_t path[1024];
    DWORD size = 1024;
    const bool ok = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    if (!ok) return "";
    const auto name = std::filesystem::path(std::wstring(path, size)).filename().u8string();
    std::string s(name.begin(), name.end());
    return s == "steamtours.exe" ? "" : s;  // SteamVR Home is not a game
}

void OpenVrBackend::pulse(int which, const Haptic& h) {
    const auto e = vr::VRInput()->TriggerHapticVibrationAction(actions_[which].haptic, 0, h.seconds, h.hz, h.strength,
                                                               vr::k_ulInvalidInputValueHandle);
    static bool reported = false;
    if (e != vr::VRInputError_None && !std::exchange(reported, true)) logf("Vibration: SteamVR error %d", e);
}

int OpenVrBackend::add_panel(const char* name) {
    auto* overlay = vr::VROverlay();
    PanelOverlay panel;
    const auto e = overlay->CreateOverlay((std::string("anycockpit.") + name).c_str(), "AnyCockpit", &panel.handle);
    if (e != vr::VROverlayError_None) {
        logf("CreateOverlay %s: %s", name, overlay->GetOverlayErrorNameFromEnum(e));
        return -1;
    }
    overlay->SetOverlayFlag(panel.handle, vr::VROverlayFlags_IsPremultiplied, true);
    overlay->SetOverlayFlag(panel.handle, vr::VROverlayFlags_SideBySide_Parallel, true);
    overlay->SetOverlaySortOrder(panel.handle, kSortOrder);
    panels_.push_back(panel);
    return static_cast<int>(panels_.size()) - 1;
}

bool OpenVrBackend::show_panel(int id, ID3D11Texture2D* texture, const Panel& panel, vr::TrackedDeviceIndex_t device) {
    auto* overlay = vr::VROverlay();
    PanelOverlay& p = panels_[id];
    overlay->SetOverlayWidthInMeters(p.handle, 2 * panel.half);
    vr::EVROverlayError e;
    if (device == vr::k_unTrackedDeviceIndexInvalid) {
        const auto m = to_vr(panel.pose);
        e = overlay->SetOverlayTransformAbsolute(p.handle, kSpace, &m);
    } else {
        const auto m = to_vr(inverse(from_vr(poses_[device].mDeviceToAbsoluteTracking)) * panel.pose);
        e = overlay->SetOverlayTransformTrackedDeviceRelative(p.handle, device, &m);
    }
    if (e == vr::VROverlayError_None) {
        const vr::Texture_t t{texture, vr::TextureType_DirectX, vr::ColorSpace_Auto};
        e = overlay->SetOverlayTexture(p.handle, &t);
    }
    if (e == vr::VROverlayError_None && !p.visible) {
        e = overlay->ShowOverlay(p.handle);
        p.visible = e == vr::VROverlayError_None;
    }
    if (e != last_submit_error_) {
        last_submit_error_ = e;
        logf("Panel: %s", overlay->GetOverlayErrorNameFromEnum(e));
    }
    return e == vr::VROverlayError_None;
}

void OpenVrBackend::hide_panel(int id) {
    if (!panels_[id].visible) return;
    panels_[id].visible = false;
    vr::VROverlay()->HideOverlay(panels_[id].handle);
}

bool OpenVrBackend::visible(const ScenePanel& panel) const {
    return in_view(view_[0], eye_pose(0), panel.center, panel.radius) || in_view(view_[1], eye_pose(1), panel.center, panel.radius);
}

void OpenVrBackend::present(Renderer& renderer, const std::vector<ScenePanel>& panels) {
    const Eyes eyes{eye_pose(0).p, eye_pose(1).p};
    std::map<int, bool> shown, drawn;
    renderer.begin_frame();
    std::vector<const ScenePanel*> order;
    for (const ScenePanel& s : panels)
        if (visible(s)) order.push_back(&s);
    std::sort(order.begin(), order.end(), [](const ScenePanel* a, const ScenePanel* b) { return a->layer < b->layer; });
    std::vector<Standing> under;
    for (const ScenePanel* one : order) {
        const ScenePanel& s = *one;
        const auto [it, added] = scene_.try_emplace(s.id);
        ScreenPanel& p = it->second;
        if (added) {
            p.overlay = add_panel(("panel." + std::to_string(s.id)).c_str());
            p.picture.create(renderer, s.radius);
        }
        if (p.overlay < 0 || !p.picture.ready()) continue;
        shown[s.id] = true;
        drawn[s.id] = p.picture.update(renderer, s, under, head_.p, eyes);
        under.push_back({s.center, s.radius, p.picture.panel()});
    }
    renderer.end_frame();
    for (const ScenePanel& s : panels) {
        if (!shown.count(s.id)) continue;
        const ScreenPanel& p = scene_[s.id];
        if (PanelOverlay& o = panels_[p.overlay]; o.layer != s.layer) {
            o.layer = s.layer;
            vr::VROverlay()->SetOverlaySortOrder(o.handle, static_cast<uint32_t>(kSortOrder + s.layer));
        }
        if (!drawn[s.id] && panels_[p.overlay].visible) continue;  // SteamVR has it already
        show_panel(p.overlay, renderer.texture(p.picture.target()), p.picture.panel(), s.hand >= 0 ? hands_[s.hand].index : vr::k_unTrackedDeviceIndexInvalid);
    }
    for (const auto& [id, p] : scene_)
        if (p.overlay >= 0 && !shown.count(id)) hide_panel(p.overlay);
}

bool OpenVrBackend::worn() const {
    const auto level = system_->GetTrackedDeviceActivityLevel(vr::k_unTrackedDeviceIndex_Hmd);
    return level == vr::k_EDeviceActivityLevel_UserInteraction || level == vr::k_EDeviceActivityLevel_Unknown;
}

OpenVrBackend::Load OpenVrBackend::controller_model(int which, vr::RenderModel_t** model) const {
    char name[vr::k_unMaxPropertyStringSize] = {};
    system_->GetStringTrackedDeviceProperty(hands_[which].index, vr::Prop_RenderModelName_String, name, sizeof name);
    const auto e = vr::VRRenderModels()->LoadRenderModel_Async(name, model);
    if (e == vr::VRRenderModelError_Loading) return Load::Pending;
    logf("%s controller model '%s': %s", kSide[which], name, vr::VRRenderModels()->GetRenderModelErrorNameFromEnum(e));
    return e == vr::VRRenderModelError_None ? Load::Done : Load::Failed;
}

}  // namespace anycockpit
