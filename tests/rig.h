// The menu and the cockpit together, for the tests of the editor.
#pragma once

#include <doctest.h>

#include <fstream>
#include <set>

#include "core/grid.h"
#include "core/language.h"
#include "editor/assign.h"
#include "editor/changes.h"
#include "controls/control.h"
#include "editor/editor.h"

using namespace anycockpit;
using doctest::Approx;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
constexpr float kDt = 1 / 72.0f;

HandFrame idle() {
    HandFrame f;
    f.valid = true;
    f.state.palm = f.aim = translation({0, 5, 0}) * rotation({1, 0, 0}, 90);
    f.fingertip = {0, 5, 0};
    return f;
}

std::vector<Material> materials() {
    std::vector<std::string> problems;
    const auto all = load_materials(kRoot / "assets/materials", problems);
    REQUIRE(problems.empty());
    return all;
}

// The whole thing on a copy of tests/profiles, because the player edits the real ones, with the menu fixed in front.
struct Rig {
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "anycockpit_test_profiles";
    Profile start;
    std::unique_ptr<Cockpit> cockpit;
    std::unique_ptr<Editor> editor;
    std::array<HandFrame, 2> hands{idle(), idle()};
    Pose head;

    explicit Rig(const std::string& name = "hotas") {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        for (const char* p : {"hotas.json", "xbox.json"}) std::filesystem::copy_file(kRoot / "tests/profiles" / p, folder / p);
        start = parse_profile(read_json(folder / (name + ".json")));
        cockpit = std::make_unique<Cockpit>(start, load_control_types(kRoot / "assets/controls"));
        editor = std::make_unique<Editor>(*cockpit, start, folder / (name + ".json"), Memory{}, folder / "user.memory");
        editor->pin(translation({0, 2, -0.4f}));
        step();
    }
    ~Rig() { std::filesystem::remove_all(folder); }

    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) {
            cockpit->update(hands, kDt);
            editor->update(head, true, {}, kDt);
        }
    }
    // Pokes the button with the right index finger.
    void tap(const std::string& text) {
        CAPTURE(text);
        const int pad = editor->menu().pad_of(text);
        REQUIRE(pad >= 0);
        tap_pad(pad);
    }
    void tap_pad(int pad) {
        const Vec3 at = cockpit->menu_pose().apply(editor->menu().pads()[pad].center);
        for (const float height : {0.02f, -0.004f, -0.004f, 0.02f}) {
            hands[1].fingertip = at + Vec3{0, height, 0};
            step();
        }
        hands[1] = idle();
        step();
    }
    // On the page "Add a control", whatever section it is in.
    void pick(const std::string& name) {
        CAPTURE(name);
        for (const auto& [section, title] : sections()) {
            if (editor->menu().pad_of(name) >= 0) break;
            if (editor->menu().pad_of(title) >= 0) tap(title);
        }
        tap(name);
    }
    void scroll_down() {  // to the end of a list
        hands[1].state.stick_y = -1;
        step(200);
        hands[1] = idle();
        step();
    }
    bool shows(const std::string& text) const { return editor->menu().has(text); }
    const Placement& control(const std::string& id) const {
        for (const auto& c : editor->profile().controls)
            if (c.id == id) return c;
        throw std::runtime_error("no " + id);
    }
};

}  // namespace
