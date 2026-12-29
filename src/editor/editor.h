// Building a cockpit inside VR: a menu opened by a button on the left wrist, and moving controls by hand.
// Owns the profile. All changes go through change(), which makes them undoable and shows them in the cockpit.
#pragma once

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/config.h"
#include "core/gloves.h"
#include "core/materials.h"
#include "editor/changes.h"
#include "editor/drop.h"
#include "editor/layout.h"
#include "editor/library.h"
#include "editor/menu.h"
#include "editor/names.h"
#include "editor/sheet.h"
#include "interact/cockpit.h"

namespace anycockpit {

struct NamedColor { const char* name; Vec3 color; };
extern const std::array<NamedColor, 8> kColors;    // offered for the light
extern const std::array<NamedColor, 12> kCovers;  // for controls and gloves

class Editor {
public:
    // `file` is the profile that is loaded in the cockpit, `memory_file` the user.json that `memory` was read from.
    Editor(Cockpit& cockpit, Profile profile, std::filesystem::path file, Memory memory, std::filesystem::path memory_file, const std::filesystem::path& folder = {});  // `folder`: of the profiles, if the file is in one of a game or a template

    void offer(std::vector<Glove> gloves, std::vector<Material> materials) { gloves_ = std::move(gloves), materials_ = std::move(materials); }

    void offer_windows(std::function<std::vector<WindowName>()> open) { open_windows_ = std::move(open); }  // to show in the cockpit

    // The game that is running now, "" for none. Loads the profile kept for it if `follow` is set.
    void set_game(const std::string& executable, bool follow);

    // After Cockpit::update(). `carrier` is the pose of the left hand model: palm +X, fingers -Z, wrist 16 cm behind.
    void update(const Pose& head, bool carrier_valid, const Pose& carrier, float dt);

    const Profile& profile() const { return profile_; }
    const std::filesystem::path& file() const { return file_; }
    const Menu& menu() const { return menu_; }
    bool open() const { return shown_; }
    const WristButton& wrist_button() const { return wrist_button_; }
    bool unsaved() const { return unsaved_; }
    bool take_recentre() { return std::exchange(recentre_, false); }

    // What goes out: normally everything; while a channel is being bound in the game only that one.
    const std::vector<Binding>& bindings() const { return outgoing_; }
    int bindings_version() const { return version_; }  // changes when targets may have been left pressed
    Channels channels() const;

    // For the window on the desktop. `edit` must leave the controls and bindings alone.
    void adjust(const std::function<void(Profile&)>& edit, bool undoable = true);
    void save() { save(file_); }
    void open(const std::string& profile);  // discards unsaved changes

    // The tab "Editor" of the window, see edits.cpp. Controls are named by their ids; one that is gone by now is left alone.
    std::shared_ptr<const Sheet> sheet() const;
    std::string selected_id() const { return selected() ? selected()->id : ""; }
    void select(const std::string& control);
    void name_control(const std::string& control, int mark, const std::string& text, bool undoable);  // mark 0: the control itself
    void set_setting(const std::string& control, const std::string& key, const nlohmann::json& value);
    void step_setting(const std::string& control, const std::string& key, int by);
    void set_model(const std::string& control, const std::string& type);
    void bind(const std::string& channel, const std::string& when, const std::string& target);  // target "": to nothing
    void invert(const std::string& channel, const std::string& when);
    void set_cover(const std::string& control, const std::string& cover);  // see Sheet::Control::cover
    void set_response(const std::string& control, const std::string& axis, const std::string& field, float value, bool undoable);  // see Tunable
    void reset_response(const std::string& control, const std::string& axis);
    void add_new(const std::string& type, const Drop* drop);  // nullptr: at its usual place
    void move_to(const std::string& control, const Drop& drop);
    void copy(const std::string& control);
    void erase(const std::string& control);  // with the bindings that depend on it
    bool can_undo() const { return !undo_.empty(); }
    void undo();

    const std::string& game() const { return game_; }
    bool kept_for_game() const { return !game_.empty() && library_.profile_for(game_) == file_name(); }
    void keep_for_game(bool keep) { keep_for_game(keep ? file_name() : std::string()); }
    std::string file_name() const;  // of the profile, as the Library calls it
    std::string shown_name() const;  // the same for people
    const Library& library() const { return library_; }
    void say(const std::string& text);  // shown for a few seconds
    std::string message() const { return status_left_ > 0 ? status_ : ""; }
    void pass_time(float dt) { status_left_ -= dt; }  // while there is no headset to call update()
    bool detailed_log() const { return library_.memory.detailed_log; }
    void set_detailed_log(bool on);
    const std::string& language() const { return library_.memory.language; }
    void set_language(const std::string& code);  // "": that of Windows

    const std::vector<std::string>& pictured() const { return pictured_; }  // the profiles whose pictures the menu shows

    bool wants_devices() const { return page_ == Page::Follow && shown_; }  // see Cockpit::set_devices(): one is being chosen

    void pin(const Pose& pose);  // keeps the menu open there, for pictures and tests
    void show(int page, int section = 1);  // likewise; selects something to show

private:
    enum class Page { Main, Controls, Add, Control, Settings, Curves, Bindings, Channel, Axis, Button, Key, Xbox, Look, Colors, Gloves, Profiles, Materials, Name, When, Confirm, Dress, Window, Marks, Follow, Undock, Size, General, Own, Games };
    enum class Tab { Cockpit, Control, Look, Profile, General };

    void change(const std::function<void(Profile&)>& edit, bool undoable = true);
    void refresh();  // outgoing bindings
    void go(Page page);
    void follow(int used);  // the page of the control that was used last
    void build();
    Tab tab() const;
    std::string pointed_hint() const;  // about what a finger or a ray is on
    void header(const std::string& title);  // of the first page of a tab
    void header(const std::string& title, Page back);
    void controls_list();
    void guarded(const std::function<void()>& f);  // says what went wrong

    // Each in pages_*.cpp, by tabs.
    void main_page();
    void control_page();
    void on_board(const Placement& p, int n);
    std::vector<int> joined_to(const std::string& id) const;  // panels at its edges, and at theirs
    void undock(int n);
    void undock_page();
    void add_turn(int row, const std::string& name, const Placement& p, int n, float Mount::* what, float step);  // degrees
    void settings_page();
    void curves_page();
    void name_page();
    // The page with the letters. `text` is what has been typed, `type` takes what it becomes.
    void letters(const std::string& text, const std::function<void(const std::string&)>& type, size_t longest = kLongestName);
    void letters_of(const std::string& text);  // shows those it is written with
    void when_page();
    void confirm_page();
    void ask(const std::string& title, std::vector<std::string> lines, const std::string& yes, Menu::Action action, Page back);
    void type_name(const std::string& text);
    std::string typed_name() const;
    void bindings_page();
    void channel_page();
    void axis_page();
    void button_page();
    void key_page();
    void xbox_page();
    void add_page();
    void profiles_page();
    enum class Shelf { Templates, Games, Others };
    void open_shelf(Shelf shelf);  // on the page of the profiles
    std::vector<std::string> on_shelf(Shelf shelf) const;
    void own_page();  // what can be done with the profile that is open
    void with_own(std::function<void()> then);
    void games_page();  // which one the profile is for
    void take_new(const std::string& file_name, Profile profile);  // for the running game, if there is one
    std::string place_for_new() const;  // the game
    void move_profile(const std::string& game);
    void rename_game(const std::string& name);
    void look_page();
    void general_page();
    void show_transparency(int row);  // takes two rows
    void colors_page();
    void gloves_page();
    void materials_page();
    void window_page();
    void marks_page();
    void follow_page();
    void set_source(const std::string& follower, const Source* source);  // nullptr: none
    void put_into_hand();  // the control, so that it lies where the real one is
    void search();  // while the player moves the real one
    void dress_page();  // of the selected control
    void size_page();
    // The hologram and the materials. `pick` changes the cover that is shown as `now`; nullptr: none of them is.
    std::vector<Entry> covers(const Cover* now, const std::function<void(const std::function<void(Cover&)>&)>& pick);
    std::string cover_name(const Cover& cover) const;
    std::string look_name(const Placement& p) const;  // of its own look
    Cover& colored(Profile& p) const;  // whose colours the page with the colours changes
    // One of the colours that can be chosen on the page with the colours.
    enum class Tint { Light, Controls, Grips, Glove, GloveSecond };
    void open_colors(Tint tint);
    void cover_page();  // for all but the light
    std::optional<Vec3>& chosen(Profile& p) const;
    Vec3 cover_color() const;  // now

    void add_control(const std::string& type, const std::string& panel = "");  // or into a cell of the panel
    void add_bound(Profile& profile, const std::string& type, const std::string& panel);  // the new one is the last
    void copy_control();
    void remove_control(int heir = -1);  // which control gets its bindings
    void delete_control();  // asks first if more depends on it
    int heir_of(const Placement& p) const;  // the one that was added for it, as it seems; -1: none
    void rename_profile(const std::string& name);
    void remove_profile();
    void set_target(const std::string& target);
    void save(const std::filesystem::path& file);
    std::string as_saved() const;  // what the file would hold
    void changed() { unsaved_ = as_saved() != saved_; }  // not if everything is as it was again
    void leave(std::function<void()> then);  // the profile; asks first what to do with unsaved changes
    void load(const std::filesystem::path& file);
    void remember();
    void keep_for_game(const std::string& profile);  // "": none
    const Placement* selected() const;
    // See Names.
    std::string display_name(const Placement& p) const;
    std::string targets_of(const std::string& channel, const std::string* when = nullptr) const;
    Names names() const { return {profile_, cockpit_.types()}; }
    std::string called(const std::string& channel) const;
    std::string stand_name(const std::string& channel) const;
    void open_channel(const std::string& channel);

    Cockpit& cockpit_;
    Profile profile_;
    std::filesystem::path file_;
    Library library_;
    std::string game_;
    Menu menu_;
    WristButton wrist_button_;
    std::vector<Glove> gloves_;
    std::vector<Material> materials_;
    std::function<std::vector<WindowName>()> open_windows_;
    std::vector<WindowName> windows_;  // when the page was opened
    std::vector<Profile> undo_;
    // Since the profile was loaded: what was deleted, for the next one of its kind, and what was added, as it was then.
    std::vector<Removed> removed_;
    struct Added { Placement control; std::vector<Binding> bindings; };
    std::vector<Added> added_;
    std::vector<Binding> outgoing_;
    int version_ = 0;

    Page page_ = Page::Main;
    int controls_top_ = 0;  // where the list of controls was left
    std::string filling_;  // the panel that the Add page puts new controls on
    std::array<Section, 2> section_{Section::Sticks, Section::Buttons};  // that this page shows: for the cockpit, for a panel
    std::string channel_;  // being bound
    std::string when_;     // under this condition; "": always
    std::string tuned_;    // Tunable::key on the page with the curves
    int named_ = 0;         // on the page with the letters: 0 the control itself, or a mark of it, from 1
    std::string follower_;  // what is being given a real axis or button, "": nothing
    std::optional<Search> search_;
    int mark_ = 1;  // whose settings are shown on the page of the positions
    bool typing_ = false;   // a name is undone as a whole, not by letters
    bool naming_profile_ = false;
    enum class NamingGame { No, New, Old } naming_game_ = NamingGame::No;
    Shelf shelf_ = Shelf::Templates;
    std::vector<std::string> pictured_;
    std::string draft_;     // of the name of the profile: a file is not renamed letter by letter
    std::string letters_;   // code of the language whose letters are shown
    struct Question { std::vector<std::string> lines; std::string title, yes; Menu::Action action; Page back = Page::Main; std::string other = {}; Menu::Action other_action = nullptr; } question_;
    std::string title_, status_;
    Menu::Action back_;
    float status_left_ = 0;
    std::string saved_;  // as_saved() of the profile in the file
    bool unsaved_ = false, recentre_ = false, snap_ = true;
    Tint tint_ = Tint::Light;
    Page colors_from_ = Page::Look;
    int button_device_ = 1, button_number_ = 1;
    bool modifiers_[3] = {};  // Ctrl, Shift, Alt
    bool only_this_ = false;
    static constexpr float kSignalDelay = 3.0f;
    float signal_ = -1;  // seconds since the signal was asked for, -1: none

    bool pinned_ = false, shown_ = false;
    bool wrist_shown_ = false;
    float turned_for_ = 0;
    Pose pose_, wrist_pose_;
};

}  // namespace anycockpit
