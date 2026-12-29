#include "app/engine.h"

#include <windows.h>

#include <algorithm>
#include <chrono>

#include "core/language.h"
#include "platform/log.h"
#include "platform/screens.h"
#include "vr/backend.h"

namespace anycockpit {

namespace {

constexpr float kPublishEvery = 0.2f;  // seconds

}  // namespace

void choose_language(const std::filesystem::path& root, const std::string& code) {
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0);
    std::string system;
    for (const wchar_t* c = name; *c && *c != L'-'; ++c) system += static_cast<char>(*c);  // "ru-RU" -> "ru"
    init_languages(root / "assets/lang", system);
    std::string chosen = code;
    try {
        if (chosen.empty()) chosen = Memory::load(root / "user.json").language;
    } catch (const std::exception&) {  // reported by the engine
    }
    use_language(chosen);
}

Engine::Engine(const std::filesystem::path& root, EngineOptions options) : root_(root), options_(std::move(options)) {
    const std::filesystem::path folder = player_profiles(root_);
    const auto file = [&](const std::string& name) { return profile_file(root_, name); };
    const std::filesystem::path memory_file = root_ / "user.json";
    Memory memory;
    try {
        memory = Memory::load(memory_file);
    } catch (const std::exception& e) {
        logf("%s", e.what());
    }
    std::string name = options_.profile.empty() ? memory.profile : options_.profile;
    std::vector<std::string> problems;
    looks_ = {load_gloves(root / "assets/gloves"), load_materials(root / "assets/materials", problems), load_heads(root / "assets/heads", problems)};
    const auto types = usable_control_types(root_ / "assets/controls", problems);
    for (const std::string& p : problems) logf("Left out: %s", p.c_str());
    std::string failed;  // the profile
    const auto load = [&] {
        const Profile profile = parse_profile(read_json(file(name)), types);
        cockpit_ = std::make_unique<Cockpit>(profile, types);
        editor_ = std::make_unique<Editor>(*cockpit_, profile, file(name), memory, memory_file, folder);
        editor_->offer(looks_.gloves, looks_.materials);
        editor_->offer_windows(open_windows);
    };
    if (!options_.profile.empty()) {
        load();
    } else {
        try {
            if (name.empty() || !std::filesystem::exists(file(name))) name = "template:hotas";
            load();
        } catch (const std::exception& e) {
            if (name == "template:hotas") throw;
            logf("%s", e.what());
            failed = std::exchange(name, "template:hotas");
            load();
        }
    }
    if (!failed.empty()) editor_->say(tr("Profile {} could not be loaded, see the log", failed));
    else if (!problems.empty()) editor_->say(tr("Some controls could not be loaded, see the log"));
    logf("Profile '%s': %zu controls, %zu bindings", name.c_str(), editor_->profile().controls.size(), editor_->bindings().size());
    if (options_.picture.empty()) {
        watch_ = std::make_unique<Watch>(folder);
        seen_ = watch_->seen();
    }
    publish();
}

Engine::~Engine() = default;

int Engine::post(Command command) {
    const std::lock_guard lock(mutex_);
    commands_.push_back(std::move(command));
    return ++posted_;
}

Status Engine::status() const {
    const std::lock_guard lock(mutex_);
    return status_;
}

void Engine::pause_outputs(bool on) {
    paused_ = on;
    outputs_.clear();
    if (!on && running_) outputs_ = make_outputs();
    if (watch_) watch_->pause(on);
}

void Engine::carry_out() {
    std::vector<Command> now;
    {
        const std::lock_guard lock(mutex_);
        now.swap(commands_);
    }
    if (now.empty()) return;
    for (const Command& c : now) c(*this);
    done_ += static_cast<int>(now.size());
    since_publish_ = kPublishEvery;
    if (watch_) watch_->look_again();  // a profile may have been saved
}

void Engine::publish() {
    Status s;
    s.running = running_;
    s.fps = fps_, s.gpu_ms = gpu_ms_;
    s.game = editor_->game(), s.file = editor_->file_name(), s.message = editor_->message(), s.language = editor_->language();
    if (watch_ && !paused_) {
        const Surroundings last = std::exchange(seen_, watch_->seen());
        // What failed to open is tried again only by new outputs.
        const bool repaired = (seen_.vjoy == DriverState::Ready && last.vjoy != DriverState::Ready) || (seen_.xbox_driver && !last.xbox_driver);
        if (repaired && running_) outputs_.clear(), outputs_ = make_outputs();
    }
    s.shown_file = editor_->shown_name();
    for (const Template& t : editor_->library().templates()) s.templates.emplace_back(t.id, t.name);
    s.profiles = seen_.profiles, s.vjoy = seen_.vjoy, s.xbox_driver = seen_.xbox_driver;
    const Profile& p = editor_->profile();
    s.look.cover.style = p.cover.style, s.look.cover.material = p.cover.material, s.look.gloves = p.gloves, s.look.watch = p.watch, s.look.color = p.color, s.look.opacity = p.opacity, s.look.reveal = p.reveal;
    s.look.haptics = p.haptics, s.look.sound = p.sound, s.look.hide_both_controllers = p.hide_both_controllers;
    s.unsaved = editor_->unsaved(), s.kept_for_game = editor_->kept_for_game(), s.detailed_log = editor_->detailed_log();
    s.uses_xbox = std::any_of(p.bindings.begin(), p.bindings.end(), [](const Binding& b) { return b.target.starts_with("xbox:"); });
    if (const std::pair now{editor_->bindings_version(), editor_->language()}; !want_sheet_) sheet_.reset();
    else if (!sheet_ || sheet_of_ != now) sheet_ = editor_->sheet(), sheet_of_ = now;
    s.sheet = sheet_, s.selected = editor_->selected_id(), s.can_undo = editor_->can_undo();
    s.commands_done = done_;
    const std::lock_guard lock(mutex_);
    status_ = std::move(s);
}

void Engine::idle(float dt) {
    since_publish_ += dt;
    editor_->pass_time(dt);
    editor_->set_game("", false);
    carry_out();
    if (since_publish_ >= kPublishEvery) since_publish_ = 0, publish();
}

int Engine::run(IVrBackend& vr, Renderer& renderer, OpenVrBackend* steamvr) {
    Flight flight(options_, *cockpit_, *editor_, looks_, vr, renderer, steamvr);
    if (options_.picture.empty() && !paused_) outputs_ = make_outputs();
    running_ = true;
    if (watch_) watch_->flying(true);
    recentre_ = false;
    fps_ = gpu_ms_ = 0;

    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    while (!stop_ && !flight.exit_code() && vr.next_frame()) {
        const auto now = Clock::now();
        const float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        carry_out();
        since_publish_ += dt;
        if (since_publish_ >= kPublishEvery) since_publish_ = 0, publish();
        if (std::exchange(recentre_, false)) flight.recentre();
        flight.frame(dt, outputs_);
        fps_ = flight.report().fps, gpu_ms_ = flight.report().gpu_ms;
    }
    flight.end(outputs_);
    outputs_.clear();
    running_ = false;
    if (watch_) watch_->flying(false);
    fps_ = gpu_ms_ = 0;
    publish();
    return flight.exit_code().value_or(0);
}

}  // namespace anycockpit
