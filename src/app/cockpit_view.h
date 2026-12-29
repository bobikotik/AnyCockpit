// Turns the cockpit and the hands into things to draw.
#pragma once

#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "controls/head.h"
#include "core/order.h"
#include "interact/cockpit.h"
#include "platform/screens.h"
#include "render/glove.h"
#include "render/model.h"
#include "core/lettering.h"
#include "render/text.h"
#include "render/wristwatch.h"
#include "vr/backend.h"

namespace anycockpit {

class CockpitView {
public:
    std::vector<Pose> rest_hand(int which) const { return hands_[which].bare.points.empty() ? std::vector<Pose>{} : hands_[which].bare.rest_bones(); }
    // Models that cannot be loaded are only logged.
    CockpitView(Renderer& renderer, const std::map<std::string, ControlType>& types, const std::filesystem::path& hands_folder, const std::vector<Glove>& gloves,
                const std::vector<Material>& materials, const std::vector<Head>& heads);

    float backlight = 0;  // Profile::backlight
    std::optional<float> glove_opacity;  // see Profile; that of a hand which holds something is in the look of what it holds
    bool reveal = true;  // faded controls show up near a free hand
    Wrist watch = Wrist::None;
    Screens* screens = nullptr;
    std::string time, flown;  // shown on it
    void picture(const std::string& id, const Profile* profile, const std::map<std::string, ControlType>& types);  // for the miniatures that ask for this name; nullptr: none
    void wear(const std::string& glove, const Paint& paint = {});  // an unknown one: the default
    void cover_with(const Cover& all, std::vector<Look> each);  // the menu and the hands, and every control of the profile
    std::vector<ScenePanel> build(const Cockpit& cockpit, const IVrBackend& vr);

private:
    struct Piece {
        std::string node;
        int mesh = 0;
        Color color;
        Vec3 low, high;  // its corners
    };
    // One for every look that is in use.
    struct Covering {
        Cover cover;
        Material material;  // with the colours of the player
        std::map<std::string, std::vector<Coat>> coats;  // by control type, for its pieces
        void paint(Item& item, const Coat& coat) const;
    };
    const Covering& covering(int instance) const { return coverings_[covered_.at(static_cast<size_t>(instance))]; }
    float opacity(int instance) const { return looks_.at(static_cast<size_t>(instance)).opacity; }
    // Each makes one picture of the scene, or a part of it.
    std::optional<ScenePanel> control_picture(const Cockpit& cockpit, int instance, const IVrBackend& vr);
    std::optional<ScenePanel> away_picture(const Cockpit& cockpit, int instance, const IVrBackend& vr);  // of what has left it, see IControl::away()
    void finish(ScenePanel& panel, const Cockpit& cockpit, int instance);  // the look of what is in it
    void add_holders(ScenePanel& panel, const Cockpit& cockpit, int instance, const IVrBackend& vr);
    ScenePanel menu_picture(const Cockpit& cockpit);
    ScenePanel seam_picture(const Cockpit::Seam& seam, int hand, const IVrBackend& vr);  // what the button would do to the panels there
    ScenePanel hand_picture(const Cockpit& cockpit, int which, const HandInput& hand);
    // Ids of the pictures: a control has its index, and what has left it that index from kAwayPanel on.
    static constexpr int kAwayPanel = 450, kMenuPanel = 900, kWristPanel = 901, kSeamPanel = 902, kHandPanel = 1000;
    struct HeldHand { Pose device; std::vector<Pose> bones; };
    HeldHand held_hand(int which, const Cockpit& cockpit, const HandInput& hand) const;
    static Pose place(const Cockpit::Instance& i, const Pose& world, const std::string& node);
    static void style(std::vector<Item>& items, size_t from, const Cover& as);
    enum class Nodes { All, Base, Rest };
    void add_model(std::vector<Item>& items, const Cockpit& cockpit, int instance, Nodes which = Nodes::All);
    template <typename Place> void add_pieces(std::vector<Item>& items, const std::string& type, const IControl& control, const Covering& made, float glow, int side, const Place& place, Nodes which = Nodes::All);
    template <typename Place> void add_head(std::vector<Item>& items, const std::string& type, const IControl& control, const Covering& made, float glow, int side, const Place& place);
    void add_piece(std::vector<Item>& items, const IControl& control, const Covering& made, const Piece& piece, const Coat& coat, float glow, const Pose& at) const;
    void see_controllers(const IVrBackend& vr);
    bool has_head(const std::string& type, const IControl& control) const { return !heads_.empty() && !own_heads_.count(type) && control.held_buttons(0) && control.held_buttons(0)->palm(0); }
    int cap_of(const std::string& type) const;  // the shape for its blocks: the model may bring its own
    static void add_block(std::vector<Item>& items, const Pose& world, const Block& b, int cap, float glow, const Covering& made, bool painted);
    void add_miniature(std::vector<Item>& items, const Pose& menu, const Miniature& m, float glow);
    void measure_sample(const ControlType& type, const std::vector<ModelPiece>& model, const std::vector<ModelPiece>& head);
    void add_decoration(std::vector<Item>& items, const Cockpit& cockpit, int instance);  // or Cockpit::kMenu
    void add_inscriptions(std::vector<Item>& items, const Cockpit& cockpit, int instance);
    void light_up(const Cockpit& cockpit, const IVrBackend& vr, float blend);
    static void stack(std::vector<ScenePanel>& panels, const std::vector<std::optional<Seen::Flat>>& flat, const Pose& head);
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
    void add_hand(std::vector<Item>& items, int which, const Pose& device, const HandInput& hand, float alpha = 0.8f, std::optional<float> wanted = std::nullopt);
    void add_watch(std::vector<Item>& items, int which, const Pose& device, const HandInput& hand);

    float wanted_opacity(const Cockpit& cockpit, int instance, const IVrBackend& vr) const;
    float wanted_glow(const Cockpit& cockpit, int instance, const IVrBackend& vr) const;

    Renderer& renderer_;
    TextRenderer text_;
    std::map<std::string, Lettering> lettering_;  // of the inscriptions; there is room for them on one thing only
    std::map<std::string, std::vector<Piece>> models_;  // by control type, and those of the heads by head_model()
    std::vector<Head> heads_;
    size_t head_of_[2] = {};         // which of them each hand has
    std::string controller_[2];      // as SteamVR calls it
    std::set<std::string> own_heads_;  // types whose models have the buttons of the controller themselves
    struct Sample {  // one of each type at rest, for the miniatures
        std::unique_ptr<IControl> control;
        Vec3 low, high;  // what it takes, seen as a miniature is
    };
    std::map<std::string, Sample> samples_;
    struct Scene {  // what is held in a cockpit, as a miniature
        std::unique_ptr<Cockpit> cockpit;
        std::vector<Covering> coverings;
        std::vector<size_t> covered;  // by instance
        std::map<size_t, Vec3> moved;  // what is shown of them, and how far it is moved: closer together
        Vec3 color;                   // of its light
        Vec3 low, high;
    };
    std::map<std::string, Scene> scenes_;
    void add_scene(std::vector<Item>& items, const Pose& menu, const Miniature& m, const Scene& scene, float glow);
    void bounds(const Cockpit& cockpit, const Cockpit::Instance& i, Vec3& low, Vec3& high) const;  // as seen in a miniature
    Covering covering_of(const Cover& cover) const;
    size_t place_of(std::vector<Covering>& all, const Cover& cover) const;
    HandModel hands_[2];
    std::vector<Glove> gloves_;
    std::vector<Material> materials_;
    std::vector<Covering> coverings_;  // the first one for the menu and the hands
    std::vector<size_t> covered_;      // by instance: which of them
    std::vector<Look> looks_;          // by instance
    std::string worn_;
    Paint glove_paint_;
    bool painted_ = false;  // the glove has colours of its own
    void add_screen(std::vector<Item>& items, const Pose& world, const Screen& screen, const Pose& head);
    int sheet_ = 0;  // flat, for the pictures of windows
    int block_ = 0;  // shape for blocks of controls that bring none
    std::vector<float> glow_, shown_;  // by instance: light and opacity
    std::chrono::steady_clock::time_point last_;
};

}  // namespace anycockpit
