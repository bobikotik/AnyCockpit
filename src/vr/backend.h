// What the app needs from a VR system. Implementations: SteamVR (openvr_backend) and a desktop window (desktop_backend).
#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/haptics.h"
#include "core/panel.h"
#include "render/renderer.h"

namespace anycockpit {

enum Hand { kLeft = 0, kRight = 1 };

struct HandInput {
    bool valid = false;    // tracked and delivering input
    bool bare = false;     // seen by the headset, without a controller
    bool tracked = false;  // only `device` and `index` are usable, e.g. while the SteamVR menu owns the input
    Pose pose;             // the palm (SteamVR "handgrip")
    Pose device;           // origin of the controller and hand models, about 10 cm ahead of the palm on Quest controllers
    Pose aim;              // where the index finger points: -Z, from its tip
    Vec3 fingertip;        // of the index finger
    unsigned index = ~0u;  // tracked device
    std::string controller;  // which one, as SteamVR calls it; "": not known
    float grip = 0, trigger = 0;
    float stick_x = 0, stick_y = 0;
    bool stick_click = false, lower = false, upper = false;  // lower/upper: A/B or X/Y
    bool thumbrest = false;                                  // touched
    std::vector<Pose> bones;                                 // relative to `device`; empty if there is no skeleton
};

// Things that move together, shown on one stereo panel.
struct ScenePanel {
    int id = 0;  // the same thing keeps its id from frame to frame
    Vec3 center;
    float radius = 0;  // must not change while the thing is visible, see make_panel
    bool fine = false;  // holds small things, see panel_pixels
    int layer = 0;     // SteamVR draws a lower one first, see core/order.h
    int hand = -1;     // attached to this controller: follows it without lag
    std::vector<Item> items;
    std::vector<Item> hiding;  // of pictures that are drawn first: SteamVR would lay this one over them also where they are nearer
    bool live = false;  // changes in ways that the items do not show, like the fingers of a hand
};

class IVrBackend {
public:
    virtual ~IVrBackend() = default;
    virtual bool next_frame() = 0;  // blocks until it is time to draw; false: quit
    virtual bool head_valid() const = 0;
    virtual const Pose& head() const = 0;
    virtual const HandInput& hand(int which) const = 0;
    virtual std::string game() const { return ""; }  // executable of the running VR game, "" if there is none
    virtual void pulse(int which, const Haptic& haptic) = 0;
    virtual void capture_input(int which, bool capture) = 0;  // hide this controller's input from the game
    virtual void present(Renderer& renderer, const std::vector<ScenePanel>& panels) = 0;
    virtual float display_hz() const = 0;
    void set_palms(std::map<std::string, Pose> palms) { palms_ = std::move(palms); }  // on these controllers (HandInput::controller) the palm is here, right hand
    void set_rest_hand(int which, std::vector<Pose> bones) { rest_[which] = std::move(bones); }  // of the model; for open_hand()

protected:
    std::vector<Pose> rest_[2];
    std::map<std::string, Pose> palms_;
};

}  // namespace anycockpit
