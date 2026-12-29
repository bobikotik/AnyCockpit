// A virtual control: reacts to the hand holding it, moves its parts and publishes channels.
// To add a behaviour, derive from IControl, describe it as a Behavior in the same file and list that in factory.cpp.
#pragma once

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/channels.h"
#include "core/config.h"
#include "core/feel.h"
#include "core/hand.h"
#include "core/haptics.h"
#include "core/math.h"

namespace anycockpit {

// The hand as a control sees it; poses are in the control's own space.
struct HandState {
    Pose palm;
    float trigger = 0;
    float stick_x = 0, stick_y = 0;
    bool stick_click = false, lower = false, upper = false;
    bool thumbrest = false;  // the thumb touches its rest
    int hand = 1;  // 0 left, 1 right
};

struct GripPoint {
    Vec3 center;
    float radius = 0;  // 0: cannot be held
};

// An axis whose response can be tuned. It is kept as "response": {"<key>": {"deadzone", "curve", "gain", "out_min"}}.
struct Tunable {
    std::string key;  // as the channel is called: "x", "y", "twist", "steer", "gas"; "mini" for the thumbstick
    Response response;
    float deflection = 0;  // of the hand now, before the response
    float lock = 0;  // centre lock: nothing is sent this near to zero, even if the deadzone is smaller
    float output(float v) const {
        Response r = response;
        r.deadzone = std::max(r.deadzone, lock);
        return r.apply(v);
    }
};
// Settings that the JSON does not give are taken from `usual`. Throws if they make no sense.
Response response_from(const nlohmann::json& params, const std::string& key, Response usual);

// A surface that a free hand presses: with a finger from above, or by pointing at it and pulling the trigger.
// It lies in the control's XZ plane and faces +Y.
struct Pad {
    Vec3 center;
    float half_x = 0, half_z = 0;
    bool inert = false;  // cannot be pressed, but stops the ray
    bool finger_only = false;  // cannot be pointed at
};
Pad pad_from_json(const nlohmann::json& object);  // "center": [x, y, z], "half": [x, z]

// Drawn in addition to the model.
struct Label {
    std::string text;
    Vec3 at;  // centre of the text, which lies flat and is read from +Z
    float height = 0.01f;
    float fit = 0;  // shrunk to this width; 0: any
    bool on_light = false;  // dark, to be read on an active block
    bool on_bright = false;  // dark, whatever the style
    bool in_air = false;    // nothing is behind it: always bright
};
constexpr float kLabelFit = 0.047f;  // of a control that takes one cell of a panel
struct Block {
    Vec3 center, half;
    Vec3 color;
    int pad = -1;  // highlighted while this pad is pointed at
    bool active = false;
    float tilt = 0;  // degrees about X, + raises the far end
    float turn = 0;  // about Y, after that
};
struct Inscription {  // round a vessel: the letters go along its wall, as large as there is room for them
    std::string text;
    Pose at;           // the middle of the vessel at this height, Y along its axis; the text is in front, +Z
    float radius = 0, arc = 0, height = 0;  // metres and degrees that it may take
    bool on_bright = false;  // dark letters on a hologram; a solid wall is darker, there they are always bright
};
struct Miniature {  // a control as it looks at rest, made as small as this place; for the menu
    std::string type;  // ControlType, or a profile: then its cockpit is shown
    Vec3 at;           // the middle of the place; it stands on that
    float half_x = 0, half_z = 0;
    int pad = -1;      // as for a block
};
struct Decoration {
    std::vector<Block> blocks;
    std::vector<Label> labels;
    std::vector<Miniature> miniatures = {};
    std::vector<Inscription> inscriptions = {};
};

// Where a control shows a window of the desktop; it lies like a pad.
struct Screen {
    WindowName source;  // "": none has been chosen
    float fps = 15;
    Vec3 center;
    float half_x = 0, half_z = 0;  // the picture is fitted into this
    enum class Part { All, Left, Right } part = Part::All;  // the half of the window that is seen
    bool fill = false;  // no empty bars: what sticks out at the edges is cut off
};
// Where the picture of a window goes on it, and which part of the picture: left, far, width, height, 0..1.
struct Shown {
    float half_x = 0, half_z = 0;
    std::array<float, 4> region{0, 0, 1, 1};
};
Shown fitted(const Screen& screen, float aspect);  // width : height of the whole window
std::string screen_name(const WindowName& source);  // for people

// A node named "..._left" or "..._right" is shown only for that hand, unless both may hold the control. Returns the name without the ending.
std::string without_side(const std::string& node);

class HeldButtons;

class IControl {
public:
    virtual ~IControl() = default;

    // For controls that are held: squeezing the grip at the grip point makes the control active, and then every button
    // of that hand belongs to it.
    virtual GripPoint grip() const { return {}; }  // where to reach, moves with the control
    virtual GripPoint grip_near(Vec3 /*palm*/, int /*hand*/) const { return grip(); }  // for what can be held in many places
    virtual bool two_handed() const { return false; }  // both hands may hold it at once
    virtual void grab(const HandState&) {}
    virtual void hold(const HandState&) {}  // every frame between grab and release
    virtual void release(int /*hand*/ = 0) {}
    virtual Pose hand_anchor(int /*hand*/ = 0) const { return {}; }  // the held hand is drawn rigidly attached to this
    virtual const HeldButtons* held_buttons(int /*hand*/) const { return nullptr; }  // those of the controller, if it has them
    virtual bool seats_hand() const { return false; }  // the anchor also gives the rotation of the palm, to fit the model

    // For controls of a car. While a hand is on one of them the triggers of both hands are the pedals, whatever the other
    // hand does, and go to every such control.
    virtual bool drives() const { return false; }
    virtual void pedals(float /*left*/, float /*right*/) {}  // 0..1

    // For controls that are pressed.
    virtual const std::vector<Pad>& pads() const {
        static const std::vector<Pad> none;
        return none;
    }
    virtual void press(int /*pad*/) {}
    virtual void unpress(int /*pad*/) {}
    virtual void drag(int /*pad*/, Vec3 /*at*/) {}  // where a pressed pad is touched or pointed at, every frame
    virtual void scroll(int /*hand*/, float /*stick_y*/, float /*dt*/) {}  // only for the menu: the thumbstick of a free hand
    virtual void sink(int /*pad*/, float /*metres*/) {}  // how deep the finger is in a pressed pad; only for the looks

    // For small levers: with the finger close to this point the trigger takes hold of the lever until it is let go.
    virtual GripPoint pinch() const { return {}; }  // moves with the lever
    virtual GripPoint pinch_near(Vec3 /*finger*/) const { return pinch(); }  // for what has more than one part to take
    virtual void pinch_from(Vec3 /*finger*/) {}  // it is taken now, with the finger here: says which part
    virtual void pinched(Vec3 /*by*/) {}  // every frame: how far the hand has moved since, in the space of the control
    virtual void unpinch() {}

    virtual std::optional<Screen> screen() const { return std::nullopt; }
    virtual void fit(float /*aspect*/) {}  // width : height of what is shown now
    virtual GripPoint carry_bar() const { return {}; }  // where it is taken while arranging; radius 0: anywhere

    // For what can repeat a real joystick instead of being taken by hand: the names of its moves and buttons, as its channels are
    // called, and every frame how far the real ones are: an axis -1..1, a button 0 or 1.
    virtual std::vector<std::string> followers() const { return {}; }
    virtual void imitate(const std::map<std::string, float>& /*moves*/) {}

    // What only stands in the cockpit feels how it moves. steering(): where the player steers with this now, x + to the right,
    // y + nose up, each -1..1. sway(): every frame, how hard and where to the cockpit throws things about, in the space of the control.
    virtual Vec3 steering() const { return {}; }
    virtual void sway(Vec3 /*push*/) {}

    // What the fingers are drawn closed round, if that is not as thick as the controller.
    virtual std::optional<Rod> clasped() const { return std::nullopt; }

    // The parts whose nodes do not begin with "base" are not in their place, but within this sphere: they get a picture of their own.
    virtual std::optional<GripPoint> away() const { return std::nullopt; }

    virtual void tick(float /*dt*/) {}
    virtual std::vector<Tunable> tunables() const { return {}; }
    virtual float radius() const { return 0; }  // if the size depends on the settings; otherwise ControlType::radius holds
    virtual void join(std::optional<float> /*angle*/, Edge /*own*/) {}  // a panel or a window is joined to a panel at this angle, by this edge of its own, or no more

    virtual void publish(const std::string& id, Channels& channels) const = 0;  // always the full set of channels
    virtual Pose part(const std::string& node) const = 0;  // movement of a model node; identity if it does not move
    virtual std::vector<Binding> default_bindings(const std::string& /*id*/) const { return {}; }  // unless the profile binds the channel
    virtual bool hidden(const std::string& /*node*/) const { return false; }  // something else is in its place now
    virtual bool lit(const std::string& /*node*/) const { return false; }  // a button of the model that is on
    virtual std::optional<Vec3> tint(const std::string& /*node*/) const { return std::nullopt; }
    virtual void decorate(Decoration&) const {}
    virtual Haptic take_haptic(int /*hand*/ = 0) { return {}; }  // for the hand that holds, presses or pinches it, since the last call
};

// The controller's own buttons act as buttons of the held control:
// trigger, lower (A/X), upper (B/Y), click, and the thumbstick, which the setting "ministick" makes either
//   "axis"  a small analog joystick: mini_x (+ right), mini_y (+ up); the default
//   "hat"   a four-way switch: hat_up, hat_right, hat_down, hat_left
// The channels of the other mode exist but stay at rest, so a profile may bind both and only change the setting.
// The thumb often just lies on its rest, so a short tap on it is the button: rest_tap. rest is on for as long as it is touched.
// A button that was already down at the grab does not count until it has been released: that press was not for this control.
//
// A control may carry the head of the player's controller. "head": {"position": [x, y, z], "tilt_deg": n} is where the
// controller itself would be, its handle hanging down at n = 90. The head is a model of its own, see head.h; its nodes trigger,
// lower, upper, ministick and rest move and light up with the real buttons, and the hand is drawn exactly where it holds
// the controller. A model that has such nodes itself keeps them instead; they move like those of the Quest 3.
// "handle_deg" turns the whole handle about the palm, from the "yaw_deg" that the model was made with to this one.
// What two hands hold has a head for each, "apart" metres to either side of the middle.
// How the buttons of a controller move, in the space of all heads: metres, right hand, its handle along +Z, its palm at kPalm.
// The left one is its mirror image. The numbers here are those of the Quest 3.
struct HeadShape {
    float face_deg = 35.4f, face_roll_deg = 0;  // the face with the buttons: from +Y towards -Z, then towards -X
    Vec3 trigger_pivot{0, -0.0287f, 0.0406f}, stick_pivot{0.0052f, -0.0077f, 0.0450f};
    float trigger_swing = 16;
};
constexpr const char* kHead = "head";  // HeldButtons::part() of "head_left" and "head_right" is where the space of the heads is

class HeldButtons {
public:
    explicit HeldButtons(const nlohmann::json& params);
    Haptic update(const HandState& hand, bool gas = false);  // the click to be felt; gas: the trigger is no button now
    void imitate(const std::map<std::string, float>& moves);
    static bool is_button(const std::string& follower);  // or else an axis
    static void add_followers(std::vector<std::string>& all);
    void tick(float dt);
    void clear() { *this = HeldButtons(hat_mode_, heads_, built_, mini_); }
    void add_tunable(std::vector<Tunable>& all) const;  // the thumbstick, unless it is a hat
    Pose handle(int hand) const { return heads_ ? (*heads_)[hand] * inverse((*built_)[hand]) : Pose{}; }  // from where the model has it
    std::optional<Pose> part(const std::string& node) const;  // nullopt: not one of the head's buttons
    Pose pressed(const std::string& node, const HeadShape& shape) const;  // how a node of the head has moved, in the space of the heads
    bool lit(const std::string& node) const;
    std::optional<Pose> palm(int hand) const;  // where it sits; nullopt without a head
    void publish(const std::string& id, Channels& channels) const;

private:
    using Heads = std::optional<std::array<Pose, 2>>;  // for the left and the right hand
    HeldButtons(bool hat_mode, Heads heads, Heads built, Response mini) : hat_mode_(hat_mode), heads_(heads), built_(built), mini_(mini) {}
    struct Latch {
        bool armed = false, on = false;
        void update(bool pressed);
    };
    Latch trigger_, lower_, upper_, click_, stick_, rest_;
    float touched_for_ = 0, tap_left_ = 0;  // seconds
    bool hat_mode_;
    Heads heads_, built_;  // as they stand now, and in the model
    Response mini_;
    float pull_ = 0, lean_x_ = 0, lean_y_ = 0;  // as they are on the controller, for the looks
    float x_ = 0, y_ = 0;
    int hat_ = -1;  // 0 up, 1 right, 2 down, 3 left
};

// The parts of the menu "Add a control", in this order. A new one needs its name in sections().
enum class Section { Sticks, Throttles, Vehicles, Buttons, Dials, Panels, Trinkets };
const std::vector<std::pair<Section, std::string>>& sections();

// What the editor lets the player change; `key` is the name in the JSON.
struct Setting {
    std::string key, name;
    float low = 0, high = 0, step = 0;  // a number, unless there are choices
    std::vector<std::pair<std::string, nlohmann::json>> choices = {};
    std::string needs_key = {}, needs_value = {};  // only matters while that setting has this value: a word, "true" or "false"
    bool matters(const nlohmann::json& params) const;
    std::vector<float> (*row)(const nlohmann::json& params) = nullptr;  // a number of each mark: all as they are used now, ascending
    std::string hint = {};  // for the menu: what it is good for
};

inline Setting explained(Setting s, const std::string& hint) {
    s.hint = hint;
    return s;
}

// What a channel is called for people. "pos_" stands for "pos_1", "pos_2"..., its number goes to the {} in the name.
struct ChannelInfo {
    std::string channel, name;
    std::string axis = {};  // of vJoy that it usually has
};

// All that the menu, the check and the reference have to know of a behaviour. Nothing else knows any of them by name,
// except for the panel that carries others, see core/grid.h and core/board.h.
struct Behavior {
    std::string name;  // "behavior" in control.json
    std::unique_ptr<IControl> (*make)(const nlohmann::json& params) = nullptr;
    Section section = Section::Panels;
    Pose place = with_angles({0, -0.3f, -0.45f}, {0, 40, 0});  // of a new one, relative to the head, unless control.json has its own
    std::string label = "BTN";  // on a new one, with a number, if the model has a label
    bool inscribed = false;  // the label is not what it does, but what is written on it: it may be longer
    std::vector<ChannelInfo> channels = {};  // its own, in the order of lists, important axes first; those of HeldButtons are known. One name means the same in all of them
    std::vector<Setting> settings = {};
    std::vector<Setting> mark_settings = {};  // the same for each of its `marks`: in "params" a list with an entry for each
    std::vector<std::string> more = {};  // other names in "params" that it reads
    bool on_panels = true;  // may stand in the cells of a panel
    // Whether a channel stays at rest with these settings. The buttons of a held control are seen to by themselves.
    bool (*unused)(const std::string& channel, const nlohmann::json& params) = nullptr;
    // Whether a channel shows how the control stands, so that bindings of others may depend on it.
    bool (*stands)(const std::string& channel, const nlohmann::json& params) = nullptr;
    int (*marks)(const nlohmann::json& params) = nullptr;  // how many names in "marks" are seen with these settings
    std::string reference = {};  // lines about `more` for REFERENCE.md
    nlohmann::json all_channels = nlohmann::json::object();  // settings with which it has all of its channels
};
const std::vector<Behavior>& behaviors();  // in the order of the menu
const Behavior& behavior(const std::string& name);  // an empty one if there is none

// Throws std::runtime_error for an unknown behaviour or bad settings.
std::unique_ptr<IControl> make_control(const std::string& behavior, const nlohmann::json& params);
// Everything in the folder that also works; what does not is only named in `problems`. One bad folder must not stop the program.
std::map<std::string, ControlType> usable_control_types(const std::filesystem::path& folder, std::vector<std::string>& problems);

}  // namespace anycockpit
