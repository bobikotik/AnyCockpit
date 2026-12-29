// JSON files: control definitions (assets/controls/<type>/control.json) and profiles (profiles/<name>.json).
#pragma once

#include <nlohmann/json.hpp>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/channels.h"
#include "core/math.h"
#include "core/style.h"

namespace anycockpit {

Vec3 vec3(const nlohmann::json& array);
Pose pose_from_json(const nlohmann::json& object);  // "position" metres, "rotation" [yaw, pitch, roll] degrees

struct Angles { float yaw = 0, pitch = 0, roll = 0; };  // degrees, as in "rotation"
Angles angles(const Pose& pose);
Pose with_angles(Vec3 position, const Angles& a);
Pose snapped(const Pose& pose);  // to 5 mm and 5 degrees

// What a control takes on a panel, see core/grid.h.
struct Cells {
    int columns = 1, rows = 1;
    Vec3 mount{0, 0, 0.008f};  // the point of the control that stands in the middle of them; a small one has its label on the near side
};

// A model that can be placed. New looks and proportions need only a new folder, no code.
struct ControlType {
    std::string type;       // folder name
    std::string name;       // for people
    std::string variant;     // what sets it apart from others of its family, "" if there are none
    std::string variant_of;  // the type that stands for the family in the menu; "": itself
    std::string behavior;   // key in the control factory: "stick", "lever"...
    std::filesystem::path model;
    Vec3 center;            // sphere that encloses the model in every position
    float radius = 0;
    Cells cells;
    std::optional<Vec3> place;  // where a new one is put, relative to the head; without it, by its behaviour
    nlohmann::json params;  // the whole file, for the behaviour to read its own settings
};

struct Slot { int column = -1, row = -1; bool operator==(const Slot&) const = default; };

// Where something stands on a panel without a cell, see core/board.h: anywhere on it or, for another panel, joined to an edge.
enum class Edge { None, Far, Left, Right, Near };
struct Mount {
    Edge edge = Edge::None;
    float x = 0, z = 0;  // metres from the middle of the surface, to the right and towards the pilot; with an edge x goes along it
    float turn = 0;      // degrees
    float angle = 0;     // of a panel, degrees: + rises away from the hinge
    Edge own = Edge::Near;  // the edge of the panel itself that is at the hinge
    bool operator==(const Mount&) const = default;
};

struct Placement {
    std::string id;    // unique in the profile; prefix of the channel names
    std::string type;  // ControlType
    Pose pose;         // relative to the seat: head position, level, facing forward
    nlohmann::json params = nlohmann::json::object();  // overrides ControlType::params
    std::string panel = {};  // id of the panel it is fixed to, "" if none; then `pose` follows from the cell, see core/grid.h
    Slot slot = {};
    std::string board = {};  // or of the one it stands on without a cell; then `pose` follows from `mount`. In the file it is "panel" too
    Mount mount = {};
    // Its own look. What is not set comes from the panel it is fixed to, then from the profile.
    std::optional<Cover> cover = {};
    std::optional<float> opacity = {};
    std::optional<float> hand = {};  // opacity of a hand that holds it; else Taste::glove_opacity_held
};

// How a cockpit looks and feels as a whole: a new, empty profile takes all of it from the one before.
// A setting is a member here and a row of kTaste in config.cpp; reading, writing and checking the file follow from that.
struct Taste {
    float haptics = 1;  // strength of the vibration of the controls, 0 turns it off
    float game_vibration = 0.5f;  // of what the game sends to the Xbox gamepad, 0 turns it off
    bool hide_both_controllers = true;  // from the game while a control is held; false: only the hand that holds it
    float sound = 0.3f;  // volume of the clicks, 0 turns them off
    Cover cover;  // of the menu and of all controls without one of their own
    std::string gloves = "neutral";  // id of a Glove
    Paint glove_paint;
    std::optional<float> glove_opacity, glove_opacity_held;  // of a free hand and of one on a handle; else as it suits the style
    Wrist watch = Wrist::None;
    Vec3 color{1.0f, 0.36f, 0.05f};  // of the light: linear RGB, 0..1
    float backlight = 0;  // only in metal: 0 by day .. 1 dark controls whose letters and marks shine
    float opacity = 0.86f;  // of the controls: down to 0.5 only the dark backing fades, then the lines too; metal fades evenly; 0: invisible
    bool reveal = true;  // faded controls show up while a free hand is near

    void use_gloves(const std::string& id) {
        if (std::exchange(gloves, id) != id) glove_paint = {};
    }
    bool operator==(const Taste&) const = default;
};
std::vector<std::string> taste_fields();  // as they are called in the file

struct Profile : Taste {
    static constexpr int kVersion = 1;
    std::string name;
    std::vector<std::string> games;  // executables it is made for, e.g. "AceCombat8.exe": it is loaded when one of them runs
    std::vector<Placement> controls;
    std::vector<Binding> bindings;
};

int index_of(const Profile& profile, const std::string& id);  // among its controls, -1 if there is none
inline const Placement* find_control(const Profile& profile, const std::string& id) {
    const int n = index_of(profile, id);
    return n < 0 ? nullptr : &profile.controls[static_cast<size_t>(n)];
}
nlohmann::json all_params(const ControlType& type, const nlohmann::json& own);  // of the model, with what the player has set

constexpr float kInvisible = 0.02f;  // opacity
struct Look {
    Cover cover;
    float opacity = 1;
    std::optional<float> hand = {};  // of the one that holds it; nothing: as it suits the style
};
Look look_of(const Placement& control, const Profile& profile);

// All throw std::runtime_error with a message naming the file or the field.
std::filesystem::path utf8_path(const std::string& name);
Wrist parse_wrist(const std::string& s);  // "off", "left", "right"
nlohmann::json read_json(const std::filesystem::path& path);
ControlType parse_control_type(const std::string& type, const nlohmann::json& json, const std::filesystem::path& folder);
// A folder that cannot be used is left out and named in `problems`; without them it throws.
std::map<std::string, ControlType> load_control_types(const std::filesystem::path& folder, std::vector<std::string>* problems = nullptr);
// The folder of the player's own profiles; made if there is none. The ready ones stay in templates/.
std::filesystem::path player_profiles(const std::filesystem::path& root);
// Without .json; those in a folder, which stands for a game, as "Game/name" and before the others.
std::vector<std::string> profile_names(const std::filesystem::path& folder);
constexpr const char* kDeleted = "deleted";  // the folder there that is no game
bool is_deleted(std::string folder);  // in any case, as Windows sees it
// Without the types every control on a panel is taken to fill one cell.
Profile parse_profile(const nlohmann::json& json, const std::map<std::string, ControlType>& types = {});
std::string to_text(const Profile& profile);  // JSON
void write_file(const std::filesystem::path& path, const std::string& text);  // the old file survives a failure

}  // namespace anycockpit
