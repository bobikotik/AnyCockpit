// The placed controls of a profile and the hands using them. No VR or rendering dependencies.
#pragma once

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "controls/control.h"
#include "core/board.h"
#include "core/device.h"
#include "core/feel.h"

namespace anycockpit {

// One hand for one frame, world space.
struct HandFrame {
    bool valid = false;
    bool bare = false;  // without a controller, also while it is lost
    float grip = 0;
    HandState state;
    Pose aim;        // where the hand points: -Z
    Vec3 fingertip;  // of the index finger
};

// Squeezing the grip at a control makes it active; from then on all buttons of that hand belong to the control.
// The trigger of a hand that holds nothing works AnyCockpit itself: it takes the lever of a switch at the finger, or
// presses what the hand points at.
class Cockpit {
public:
    static constexpr int kMenu = 1 << 20;  // Pointer::instance when it is the menu

    struct Pointer {
        int instance = -1, pad = -1;
        Vec3 at;             // world space
        bool ray = false;    // pointing from a distance; otherwise the finger is close to the pad
        bool pressed = false;
        Pad area{};          // what is pressed; the menu may already show another page there
    };

    struct Instance {
        std::string id;
        ControlType type;
        nlohmann::json params;  // Placement::params
        Pose pose;  // relative to the seat
        std::optional<Pose> seat;  // its own one, see Follow::seat
        int panel = -1;  // index of the panel it is fixed to
        Slot slot;
        int on = -1;  // index of the panel it stands on without a cell
        Mount mount;
        std::optional<Board> board;  // if it is a panel or a window
        Vec3 foot;  // what touches the board, see core/board.h
        float size = 1;  // see controls/size.h
        float whole = 1;
        Vec3 base{1, 1, 1};
        Vec3 shift;
        std::unique_ptr<IControl> control;
        Follow follow;  // of a real joystick; then no hand takes it and the game gets nothing from it
        bool follows() const { return !follow.sources.empty(); }
        int holder = -1;       // hand index; one of the two if both hold it
        int last_holder = -1;
        // The hand that the model is shaped for: the one that used it last, at first the one on its side of the seat.
        int side() const { return last_holder >= 0 ? last_holder : pose.p.x < 0 ? 0 : 1; }
        bool reachable = false;  // a free hand is close enough to grab it
    };

    // Throws std::runtime_error naming the control that cannot be built.
    Cockpit(const Profile& profile, std::map<std::string, ControlType> types);
    // Shows the changed profile. Controls that did not change keep their state. Throws like the constructor and then
    // leaves everything as it was.
    void apply(const Profile& profile);
    void fit(int instance, float aspect);  // what it shows has this shape now
    const std::map<std::string, ControlType>& types() const { return types_; }

    // In editing mode the grip moves controls instead of using them, and the trigger selects. What stands on a panel or is joined to
    // one is fixed: a hand that takes any part of it moves all of it. While one hand has the whole, the other can take a single
    // part: a control comes off, a joined panel turns about its joint. The lower button (A/X) joins the
    // panel in the hand to one that is near, see seam(), or parts the joined one that the hand has taken. At the edge of what the other hand has
    // it takes no part: both hands stretch a panel, a window, a keyboard or an MFD, until one of them lets go.
    void set_editing(bool on);
    bool editing() const { return editing_; }
    void set_snap(bool on) { snap_ = on; }
    int selected() const { return selected_; }  // index into instances(), -1 if none
    void select(int instance) { selected_ = instance; }
    int take_used() { return std::exchange(used_, -1); }  // the control that was just taken or pressed, not while editing
    // The controls that have just been put down, and if there are any, also what the other hand still has: all of that has a new place.
    std::vector<int> take_moved();

    // The menu is pressed like any other control, only not by the hand that carries it. nullptr hides it.
    // `open`: it takes the controllers from the game; otherwise it is only the button that opens it.
    void set_menu(IControl* menu, const Pose& world, int carrier, bool open);
    const IControl* menu() const { return menu_; }
    bool menu_open() const { return menu_ && menu_open_; }
    const Pose& menu_pose() const { return menu_pose_; }
    // An open menu is moved by a bar from `from` to `to`, in its own space. While a hand has it, the middle of the bar belongs
    // at carried_to(); whoever calls set_menu() puts it there and turns it to the eyes.
    void set_menu_bar(Vec3 from, Vec3 to) { bar_from_ = from, bar_to_ = to; }
    bool menu_carried() const { return carrying_ >= 0; }
    bool menu_bar_near() const { return bar_near_; }  // a hand can take it
    Vec3 carried_to() const { return carried_to_; }

    void seat(const Pose& head);  // puts the whole set around this head position, level
    void set_devices(std::vector<RealDevice> devices);  // before update(); those that follow them move
    const std::vector<RealDevice>& devices() const { return devices_; }
    bool follows_any() const;
    bool misses_device() const;  // one that is followed is not there
    void update(const std::array<HandFrame, 2>& hands, float dt);
    void release_all();

    const std::vector<Instance>& instances() const { return instances_; }
    Pose world(const Instance& i) const { 
        const Pose at = i.seat.value_or(seat_) * i.pose;
        return i.whole == 1 ? at : at * scaled(i.whole);
    }
    const Pose& seat() const { return seat_; }
    int pressing_menu() const;  // the hand, or -1
    // Where the control would have to be, relative to the seat, for its handle to lie in this hand as it is held now. nullopt: the hand is not seen.
    std::optional<Pose> into_hand(int instance, int hand) const;
    int depth(int instance) const;  // how many panels it stands on, one on the other
    int pinched_by(int hand) const { return hands_[hand].pinching; }  // the same for the lever of a switch
    int held_by(int hand) const { return hands_[hand].holding; }  // index into instances(), -1 if none
    // What the lower button of this hand would do now. Both lines in the world: X along the edge, half as long as `half`.
    struct Seam {
        Pose own, other;  // the edge of the panel, and where it would come to; the same if they are joined
        float half = 0;
        bool joined = false;
    };
    std::optional<Seam> seam(int hand) const;
    Haptic take_haptic(int hand) { return std::exchange(hands_[hand].haptic, {}); }
    const Pointer& pointer(int hand) const { return hands_[hand].pointer; }
    // The game must not see the buttons of this hand. While any control is held that goes for both hands, or a game that
    // turns the controllers into a gamepad would get a second set of commands. With nothing held, e.g. in its menus, the
    // game has the controllers, except for a hand that is at a control or points at one.
    bool hidden_from_game(int hand) const { return hands_[hand].hide_for > 0; }
    std::vector<Binding> bindings(const Profile& profile) const;  // plus the defaults of channels the profile leaves unbound
    // While a hand holds a control its palm is drawn at the grip point: returns where the palm is shown, world space.
    Pose shown_palm(int hand) const;
    Channels channels() const;

private:
    struct Dock {  // which panel would join which
        int panel = -1, to = -1;
        Mount mount;
        float gap = 0;
    };
    struct Hand {
        GripLatch latch;
        int holding = -1;
        float lost_for = 0;  // seconds without tracking while holding
        Haptic haptic;
        Pointer pointer;
        bool had_tip = false, trigger = false;
        bool near_control = false;
        bool clicked = false;  // the trigger went down in this frame
        int pinching = -1;     // the instance whose lever the trigger holds
        Vec3 pinch_tip;        // the fingertip then, relative to the palm: pulling the trigger must not move the lever
        Vec3 pinch_from;       // the same in the space of the control
        bool resting = false;  // on a real joystick: whatever the fingers do there, they do to that
        std::optional<Pose> palm;  // in this frame
        int moving = -1;       // in editing mode
        bool turning = false;  // that is a joined panel, which stays at its joint
        int part = -1;         // the joined panel by which it has the whole
        bool lower = true;     // that button, in the last frame
        bool still = false;    // just joined: it does not turn before the hand really moves
        std::optional<Dock> dock;
        bool near_dock = false;  // there was one in the last frame
        bool first = true;     // the other hand had nothing then; what it takes later joins this, not the other way round
        Pose hinge_from;       // the palm that took it, in the space of the joint at 0 degrees
        Mount hinge_was;
        Pose grabbed;          // the moving control relative to the palm
        float hide_for = 0;  // seconds
        bool pedal = false;  // the trigger is a pedal; not before it was let go once
        float pull = 0;
        Vec3 last_tip;
        Pose palm_on_anchor;  // rotation of the palm relative to the control's anchor
    };
    int nearest(Vec3 palm, int hand) const;
    HandState local(const Instance& i, int hand, const HandState& world_state) const;
    void release(int hand);
    void settle(Instance& i) const;
    bool on_real(int hand, Vec3 palm) const;
    void shake();
    bool driving() const;  // a hand is on a control of a car
    void pass_pedals(const std::array<HandFrame, 2>& frames);
    void unpress(int hand);
    void point(int hand, const HandFrame& frame);
    void drag(int hand, const HandFrame& frame);
    bool pinch(int hand, const HandFrame& frame);  // true: the hand has a lever
    void edit(int hand, const HandFrame& frame, bool squeezed);
    bool carry_menu(int hand, const HandFrame& frame, bool squeezed);  // true: the hand is busy with it
    // Where a control can be taken in editing mode, in its own space. A panel offers its handle and its empty cells, so
    // that what stands on it can be taken too.
    struct Spot { Vec3 at; float radius; float behind = 0; };  // `behind`: how much nearer than others it has to be
    std::vector<Spot> spots(int instance) const;
    bool occupied(int panel, Slot slot, Cells size, int except = -1) const;
    void drop_into_cell(int instance, const Pose& wanted);
    void drop_on_board(int instance, const Pose& wanted);
    std::optional<Dock> dock_near(int hand) const;
    void put_joint(int instance, int on, const Mount& mount);  // on -1: parts it
    void dock(int hand);
    void undock(int hand, const Pose& palm);
    void start_turning(int hand, const Pose& palm);
    bool stands_on(int instance, int other) const;  // also by way of others
    static void measure(Instance& i);
    void carry(int instance);  // what stands on it goes along
    std::optional<Vec3> stretchable(int instance) const;  // half of its size in metres
    bool at_edge(int instance, Vec3 palm) const;
    void start_stretch(int instance);
    void stretch(int hand);  // both hands are there
    void end_stretch();
    void set_size(int instance, float size);  // with all that is in its cells
    int within_reach(Vec3 palm, int hand, int* part = nullptr) const;  // `part`: what the hand is at
    int carrier(int instance) const;  // the panel it stands on or is joined to, or -1
    int whole(int instance) const;    // what carries all of it, or itself
    void turn_joint(int hand, const Pose& palm);
    bool read_trigger(int hand, const HandFrame& frame);  // it went down in this frame
    int aimed_at(const Pose& aim) const;
    IControl& target(int index) { return index == kMenu ? *menu_ : *instances_[index].control; }
    Pose target_pose(int index) const { return index == kMenu ? menu_pose_ : world(instances_[index]); }

    std::map<std::string, ControlType> types_;
    IControl* menu_ = nullptr;
    Pose menu_pose_;
    int menu_carrier_ = -1;
    bool menu_open_ = false;
    Vec3 bar_from_, bar_to_, carried_to_, bar_from_palm_;
    int carrying_ = -1;  // hand
    bool bar_near_ = false;
    bool editing_ = false, snap_ = true;
    int selected_ = -1, used_ = -1;
    std::vector<int> moved_;
    struct Stretch {
        int instance = -1;
        float apart = 0, size = 1;  // of the hands, and what it was then
        Vec3 middle;                // between them, from the control, turned with it
    } stretch_;
    std::vector<Instance> instances_;
    std::vector<RealDevice> devices_;
    std::array<Hand, 2> hands_;
    bool hide_both_ = true;
    Pose seat_;
};

}  // namespace anycockpit
