// One stretch with a headset, from connecting until SteamVR quits: takes the hands from the VR system to the pilot and
// shows, plays and logs what comes of it.
#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "app/cockpit_view.h"
#include "app/sound.h"
#include "core/frame_stats.h"
#include "platform/joysticks.h"
#include "session/pilot.h"

namespace anycockpit {

class OpenVrBackend;

struct EngineOptions {
    std::string profile;   // file name without .json; "": the one used last, and then the one kept for the running game
    std::string style;     // "hologram" or "metal" instead of the style of the profile
    std::string gloves, material, watch;  // likewise
    std::filesystem::path picture;  // folder: only look, send nothing
    std::string controller;  // of the hands in a picture, or the id of a head
    std::string mirror;    // see app/cli.cpp
    int menu = -1;         // show this page of the menu
    int menu_section = 1;  // of that page
};

struct Looks {  // to choose from
    std::vector<Glove> gloves;
    std::vector<Material> materials;
    std::vector<Head> heads;  // chosen by the controllers
};

class Flight {
public:
    Flight(const EngineOptions& options, Cockpit& cockpit, Editor& editor, const Looks& looks, IVrBackend& vr, Renderer& renderer, OpenVrBackend* steamvr);

    void frame(float dt, const Outputs& outputs);
    void recentre() { pilot_.recentre(); }
    void end(const Outputs& outputs) { pilot_.release(outputs); }

    std::optional<int> exit_code() const { return exit_code_; }  // set when it is over by itself
    const FrameReport& report() const { return report_; }

private:
    void follow_game(float dt);
    bool take_seat();
    PilotInput input();
    void picture_profile();  // for the menu
    void dress();  // the look, as the profile wants it
    void feel(const PilotOutput& out);
    void note_changes();
    void measure(float dt);
    void mirror();

    const EngineOptions& options_;
    Cockpit& cockpit_;
    Editor& editor_;
    IVrBackend& vr_;
    Renderer& renderer_;
    OpenVrBackend* const steamvr_;
    Screens screens_;
    CockpitView view_;
    Pilot pilot_;
    Sound sound_;
    std::unique_ptr<Joysticks> joysticks_;  // only while something follows them
    FrameStats stats_;
    FrameReport report_;
    std::map<std::string, std::filesystem::file_time_type> pictured_;  // profiles, and how old each picture is
    std::optional<int> exit_code_;

    float flown_ = 0, since_asked_ = 1e9f;  // seconds
    std::string game_;
    ID3D11ShaderResourceView* mirrors_[2] = {};
    // Only to log when they change.
    std::filesystem::path shown_file_;
    bool menu_open_ = false, had_hand_[2] = {}, hidden_[2] = {};
};

}  // namespace anycockpit
