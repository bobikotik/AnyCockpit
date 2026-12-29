// From the hands to the game: the cockpit, its editor and the outputs, driven frame by frame by a VR system.
// Everything runs on the thread that calls run() or idle(); post() and status() may be called from any other.
#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "app/flight.h"
#include "app/watch.h"
#include "editor/editor.h"
#include "outputs/output.h"
#include "outputs/vjoy.h"

namespace anycockpit {

// What the window shows.
struct Status {
    bool running = false;  // with a headset
    float fps = 0, gpu_ms = 0;  // 0: not measured yet
    std::string game, file, message, language;
    std::vector<std::string> profiles;   // see Library
    std::vector<std::pair<std::string, std::string>> templates;  // and their names
    std::string shown_file;  // for people
    Profile look;  // without controls and bindings
    bool unsaved = false, kept_for_game = false, detailed_log = false, uses_xbox = false, xbox_driver = false;
    DriverState vjoy = DriverState::Missing;
    std::shared_ptr<const Sheet> sheet;  // only while somebody wants it, see Engine::want_sheet()
    std::string selected;  // id of a control
    bool can_undo = false;
    int commands_done = 0;
};

// Sets the language of the interface: `code`, or if it is "" the one the player chose, or else that of Windows.
void choose_language(const std::filesystem::path& root, const std::string& code = "");

class Engine {
public:
    Engine(const std::filesystem::path& root, EngineOptions options);  // throws if no profile can be loaded
    ~Engine();

    // Until the VR system ends or stop() is called. Returns an exit code.
    int run(IVrBackend& vr, Renderer& renderer, OpenVrBackend* steamvr);
    void idle(float dt);  // instead, while there is no headset

    using Command = std::function<void(Engine&)>;
    int post(Command command);  // returns what Status::commands_done will be once it has been carried out
    Status status() const;
    void want_sheet(bool on) { want_sheet_ = on; }
    void stop() { stop_ = true; }
    bool stopping() const { return stop_; }

    // For commands.
    const Looks& looks() const { return looks_; }  // from any thread
    Editor& editor() { return *editor_; }
    void recentre() { recentre_ = true; }
    void pause_outputs(bool on);  // gives the devices back, so that they can be set up

private:
    void carry_out();
    void publish();

    const std::filesystem::path root_;
    const EngineOptions options_;
    Looks looks_;  // does not change after the constructor
    std::unique_ptr<Cockpit> cockpit_;
    std::unique_ptr<Editor> editor_;
    Outputs outputs_;
    std::unique_ptr<Watch> watch_;  // none for a picture
    Surroundings seen_;
    bool running_ = false, recentre_ = false, paused_ = false;
    float fps_ = 0, gpu_ms_ = 0, since_publish_ = 1e9f;

    std::shared_ptr<const Sheet> sheet_;
    std::pair<int, std::string> sheet_of_;  // which bindings and language

    std::atomic<bool> stop_ = false, want_sheet_ = false;
    mutable std::mutex mutex_;
    std::vector<Command> commands_;
    int posted_ = 0, done_ = 0;
    Status status_;
};

}  // namespace anycockpit
