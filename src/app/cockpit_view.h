// Turns the cockpit and the hands into things to draw.
#pragma once

#include <chrono>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "interact/cockpit.h"
#include "render/glove.h"
#include "render/model.h"
#include "render/text.h"
#include "render/wristwatch.h"
#include "vr/backend.h"

namespace anycockpit {

class CockpitView {
public:
    std::vector<Pose> rest_hand(int which) const { return hands_[which].bare.points.empty() ? std::vector<Pose>{} : hands_[which].bare.rest_bones(); }
    // Models that cannot be loaded are only logged.
    CockpitView(Renderer& renderer, const std::map<std::string, ControlType>& types, const std::filesystem::path& hands_folder, const std::vector<Glove>& gloves,
                const std::vector<Material>& materials);

    float opacity = Item::kReadable;  // of the controls
    float backlight = 0;  // Profile::backlight
    bool reveal = true;  // faded controls show up near a free hand
    Wrist watch = Wrist::None;
    std::string time, flown;  // shown on it
    void wear(const std::string& glove, const Paint& paint = {});  // an unknown one: the default
    void make_of(const std::string& material, const Paint& paint = {});  // likewise; seen only in metal
    std::vector<ScenePanel> build(const Cockpit& cockpit, const IVrBackend& vr);

private:
    struct Piece {
        std::string node;
        int mesh = 0;
        Color color;
        Coat coat;  // over it
    };
    void paint(Item& item, const Coat& coat) const;
    void add_decoration(std::vector<Item>& items, const Cockpit& cockpit, int instance);  // or Cockpit::kMenu
    struct Dressed {
        HandMesh mesh;
        int id = -1, watch = -1;
        Paint paint;
        Pose face;  // of the watch, relative to the wrist
    };
    struct HandModel {
        HandMesh bare;
        std::map<std::string, Dressed> gloves;  // made when first worn
        const Dressed* now = nullptr;           // nullptr: there is no hand model
        PinchPose pinch;
        float pinching = 0;  // 0..1, how far the fingers have closed on a lever
        Vec3 shift;          // that brings them to it, world space
    };
    void pinch(int which, const Cockpit& cockpit, const HandInput& hand, float blend);
    void add_hand(std::vector<Item>& items, int which, const Pose& device, const HandInput& hand, float alpha = 0.8f);
    void add_watch(std::vector<Item>& items, int which, const Pose& device, const HandInput& hand);

    float wanted_opacity(const Cockpit& cockpit, int instance, const IVrBackend& vr) const;
    float wanted_glow(const Cockpit& cockpit, int instance, const IVrBackend& vr) const;

    Renderer& renderer_;
    TextRenderer text_;
    std::map<std::string, std::vector<Piece>> models_;  // by control type
    HandModel hands_[2];
    std::vector<Glove> gloves_;
    std::vector<Material> materials_;
    std::optional<Material> material_;  // with the colours of the player
    std::string worn_, wanted_;
    Paint glove_paint_, material_paint_;
    bool painted_ = false;  // the glove has colours of its own
    int block_ = 0;  // shape for blocks of controls that bring none
    std::vector<float> glow_, shown_;  // by instance: light and opacity
    std::chrono::steady_clock::time_point last_;
};

}  // namespace anycockpit
