#include "app/flight.h"

#include <windows.h>

#include <openvr.h>

#include "platform/log.h"
#include "vr/mirror.h"
#include "vr/openvr_backend.h"

namespace anycockpit {

namespace {

constexpr float kAskEvery = 1, kReportEvery = 10, kMirrorAfter = 3;  // seconds

HandFrame to_frame(const HandInput& h) {
    HandFrame f;
    f.valid = h.valid;
    f.bare = h.bare;
    f.grip = h.grip;
    f.state = {h.pose, h.trigger, h.stick_x, h.stick_y, h.stick_click, h.lower, h.upper, h.thumbrest};
    f.aim = h.aim;
    f.fingertip = h.fingertip;
    return f;
}

std::filesystem::path hand_models() {
    char runtime[MAX_PATH] = {};
    uint32_t length = 0;
    vr::VR_GetRuntimePath(runtime, MAX_PATH, &length);
    return std::filesystem::path(runtime) / "resources/rendermodels/vr_glove";
}

const char* side(int hand) { return hand ? "Right" : "Left"; }

}  // namespace

Flight::Flight(const EngineOptions& options, Cockpit& cockpit, Editor& editor, const Looks& looks, IVrBackend& vr, Renderer& renderer, OpenVrBackend* steamvr)
    : options_(options), cockpit_(cockpit), editor_(editor), vr_(vr), renderer_(renderer), steamvr_(steamvr), screens_(renderer), view_(renderer, cockpit.types(), hand_models(), looks.gloves, looks.materials, looks.heads),
      pilot_(cockpit, editor, options.menu, options.menu_section), sound_(editor.profile().sound), stats_(kReportEvery), shown_file_(editor.file()) {
    view_.screens = &screens_;
    for (int i = 0; i < 2; ++i) vr.set_rest_hand(i, view_.rest_hand(i));
    std::map<std::string, Pose> palms;
    for (const Head& h : looks.heads)
        for (const std::string& c : h.controllers)
            if (h.palm) palms[c] = *h.palm;
    vr.set_palms(std::move(palms));
    if (steamvr && !options_.mirror.empty())
        for (int eye = 0; eye < 2; ++eye) mirrors_[eye] = open_mirror(renderer.device(), eye);
}

void Flight::frame(float dt, const Outputs& outputs) {
    flown_ += dt;
    stats_.pass(dt);
    follow_game(dt);
    if (!vr_.head_valid() || !take_seat()) return;
    const PilotOutput out = pilot_.frame(input(), dt, outputs);
    if (out.recentred) detailf("Recentred");
    note_changes();
    dress();
    feel(out);
    for (size_t n = 0; n < cockpit_.instances().size(); ++n)
        if (const auto screen = cockpit_.instances()[n].control->screen())
            if (const float aspect = screens_.aspect(screen->source); aspect > 0) cockpit_.fit(static_cast<int>(n), aspect);
    picture_profile();
    vr_.present(renderer_, view_.build(cockpit_, vr_));
    measure(dt);
    if (mirrors_[0] && flown_ >= kMirrorAfter) mirror();
}

// One in a frame: it takes about a millisecond.
void Flight::picture_profile() {
    const Library& library = editor_.library();
    for (const std::string& id : editor_.pictured()) {
        const auto written = library.written(id);
        const auto known = pictured_.find(id);
        if (known != pictured_.end() && known->second == written) continue;
        pictured_[id] = written;
        try {
            const Profile profile = parse_profile(read_json(library.file(id)), cockpit_.types());
            view_.picture(id, &profile, cockpit_.types());
        } catch (const std::exception& e) {
            view_.picture(id, nullptr, cockpit_.types());
            logf("No picture of %s: %s", id.c_str(), e.what());
        }
        return;
    }
}

void Flight::follow_game(float dt) {
    if ((since_asked_ += dt) < kAskEvery) return;
    since_asked_ = 0;
    wchar_t time[16] = {};  // digits and a colon
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS | TIME_NOTIMEMARKER, nullptr, nullptr, time, 16);
    char flown[16];
    std::snprintf(flown, sizeof flown, "+%d:%02d", static_cast<int>(flown_) / 3600, static_cast<int>(flown_) / 60 % 60);
    view_.time.clear();
    for (const wchar_t* c = time; *c; ++c)
        if (*c > L' ' && *c < 127) view_.time += static_cast<char>(*c);
    view_.flown = flown;
    const std::string now = vr_.game();
    if (now != game_) logf("Game: %s", (game_ = now).empty() ? "none" : game_.c_str());
    editor_.set_game(game_, options_.profile.empty());
}

bool Flight::take_seat() {
    const bool pictured = !options_.mirror.empty();
    // For a picture the set is raised into view: the headset usually lies or looks straight ahead then.
    if (!pilot_.seated() && (!steamvr_ || steamvr_->worn() || pictured)) pilot_.seat(pictured ? translation({0, 0.3f, 0}) * vr_.head() : vr_.head());
    return pilot_.seated();
}

PilotInput Flight::input() {
    PilotInput in;
    for (int i = 0; i < 2; ++i) {
        const HandInput& h = vr_.hand(i);
        in.hands[i] = to_frame(h);
        if (h.valid != had_hand_[i]) detailf("%s hand: %s", side(i), !(had_hand_[i] = h.valid) ? "lost" : h.bones.empty() ? "tracked, no finger data" : "tracked");
    }
    if (const bool search = editor_.wants_devices(); options_.picture.empty() && (search || cockpit_.follows_any())) {
        if (!joysticks_) joysticks_ = std::make_unique<Joysticks>();
        in.devices = joysticks_->now();
        joysticks_->search(search || cockpit_.misses_device());
    } else {
        joysticks_.reset();
    }
    in.head = vr_.head();
    in.carrier_valid = vr_.hand(kLeft).valid;
    in.carrier = vr_.hand(kLeft).device;
    return in;
}

void Flight::note_changes() {
    if (editor_.open() != menu_open_) detailf("Menu %s", (menu_open_ = editor_.open()) ? "opened" : "closed");
    if (editor_.file() != shown_file_) {
        shown_file_ = editor_.file();
        logf("Profile '%s'", editor_.profile().name.c_str());
    }
}

void Flight::dress() {
    const Profile& profile = editor_.profile();
    sound_.set_volume(profile.sound);
    renderer_.light = {profile.color.x, profile.color.y, profile.color.z, 1};
    if (options_.gloves.empty()) view_.wear(profile.gloves, profile.glove_paint);
    else view_.wear(options_.gloves);
    const auto as_asked = [this](Cover cover) {
        if (!options_.material.empty()) cover.material = options_.material, cover.paint = {};
        if (!options_.style.empty()) cover.style = options_.style == "metal" ? Style::Metal : Style::Hologram;
        return cover;
    };
    std::vector<Look> looks;
    for (const Placement& c : profile.controls) {
        const Look look = look_of(c, profile);
        looks.push_back({as_asked(look.cover), options_.picture.empty() ? look.opacity : 1.0f, look.hand});  // in a picture it has to be seen
    }
    view_.cover_with(as_asked(profile.cover), std::move(looks));
    view_.watch = options_.watch.empty() ? profile.watch : parse_wrist(options_.watch);
    view_.backlight = profile.backlight;
    view_.reveal = profile.reveal;
    view_.glove_opacity = profile.glove_opacity;
}

void Flight::feel(const PilotOutput& out) {
    for (int i = 0; i < 2; ++i) {
        sound_.play(i, out.events[i]);
        if (out.vibration[i].strength > 0) vr_.pulse(i, out.vibration[i]);
        if (out.hide[i] != hidden_[i]) detailf("%s controller: %s", side(i), (hidden_[i] = out.hide[i]) ? "hidden from the game" : "left to the game");
        vr_.capture_input(i, out.hide[i]);
    }
}

void Flight::measure(float dt) {
    stats_.add(dt, vr_.display_hz(), renderer_.gpu_ms());
    const auto report = stats_.take();
    if (!report) return;
    report_ = *report;
    detailf("%.1f fps, late %d, worst %.1f ms, GPU %.2f ms, %.1f pictures", report_.fps, report_.late, report_.worst_ms, report_.gpu_ms,
            static_cast<float>(renderer_.take_pictures()) / static_cast<float>(report_.frames));
}

void Flight::mirror() {
    logf("GPU %.2f ms", stats_.gpu_ms());
    const bool left = save_mirror(renderer_.device(), mirrors_[0], options_.mirror + "-left.bmp");
    const bool right = save_mirror(renderer_.device(), mirrors_[1], options_.mirror + "-right.bmp");
    exit_code_ = left && right ? 0 : 2;
}

}  // namespace anycockpit
