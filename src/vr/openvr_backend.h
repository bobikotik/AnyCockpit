// SteamVR overlay application: tracking, controller input and stereo panels.
// Panels rather than projection overlays: SteamVR does not correct those for head movement, only for head rotation.
#pragma once

#include <openvr.h>

#include <map>
#include <string>
#include <vector>

#include "core/hand.h"
#include "vr/picture.h"

namespace anycockpit {

class OpenVrBackend final : public IVrBackend {
public:
    ~OpenVrBackend() override;
    bool init(const std::wstring& manifest_path, std::string& error);  // starts SteamVR if it does not run

    // Blocks until the next display frame, then samples poses predicted for the time that frame is seen.
    // Returns false when SteamVR is shutting down or has gone.
    bool next_frame() override;

    bool head_valid() const override { return head_valid_; }
    const Pose& head() const override { return head_; }
    Pose eye_pose(int eye) const;
    const HandInput& hand(int which) const override { return hands_[which]; }
    int adapter_index() const;
    float display_hz() const override { return hz_; }

    std::string game() const override;
    void pulse(int which, const Haptic& haptic) override;
    void capture_input(int which, bool capture) override { capture_[which] = capture; }
    void present(Renderer& renderer, const std::vector<ScenePanel>& panels) override;
    bool worn() const;  // somebody is wearing the headset

    int add_panel(const char* name);  // -1 on failure
    // Shows a left|right texture on the panel. With a valid `device`, SteamVR moves the panel along with that device.
    bool show_panel(int id, ID3D11Texture2D* texture, const Panel& panel,
                    vr::TrackedDeviceIndex_t device = vr::k_unTrackedDeviceIndexInvalid);
    void hide_panel(int id);

    enum class Load { Pending, Failed, Done };
    Load controller_model(int which, vr::RenderModel_t** model) const;  // the caller frees it with FreeRenderModel

    static vr::HmdMatrix34_t to_vr(const Pose& pose);
    static Pose from_vr(const vr::HmdMatrix34_t& m);

private:
    bool init_input(const std::wstring& manifest_path, std::string& error);
    void read_hands(float predicted_seconds);

    struct Actions { vr::VRActionHandle_t pose, aim, grip, trigger, stick, click, lower, upper, thumbrest, skeleton, haptic; };

    vr::IVRSystem* system_ = nullptr;
    struct PanelOverlay {
        vr::VROverlayHandle_t handle = vr::k_ulOverlayHandleInvalid;
        bool visible = false;
        int layer = 0;
    };
    struct ScreenPanel {
        int overlay = -1;
        Picture picture;
    };
    bool visible(const ScenePanel& panel) const;
    std::vector<PanelOverlay> panels_;
    std::map<int, ScreenPanel> scene_;  // by ScenePanel::id
    vr::TrackedDevicePose_t poses_[vr::k_unMaxTrackedDeviceCount]{};
    vr::VRActionSetHandle_t set_ = vr::k_ulInvalidActionSetHandle;
    Actions actions_[2]{};
    vr::VRInputValueHandle_t sources_[2]{};
    bool capture_[2] = {};
    BareHand bare_[2];
    int inactive_frames_[2] = {};
    int last_input_error_ = 0;
    HandInput hands_[2];
    Pose head_;
    Fov view_[2];  // of the eyes, a little wider than it is
    bool head_valid_ = false;
    float hz_ = 90, vsync_to_photons_ = 0;
    int last_submit_error_ = 0, lost_frames_ = 0;
};

}  // namespace anycockpit
