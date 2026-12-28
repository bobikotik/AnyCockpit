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

TEST_CASE("angles, snapping") {
    for (const Angles a : {Angles{30, 40, -20}, Angles{-170, -60, 5}, Angles{0, 0, 0}}) {
        const Angles b = angles(with_angles({}, a));
        CHECK(b.yaw == Approx(a.yaw).epsilon(0.001));
        CHECK(b.pitch == Approx(a.pitch).epsilon(0.001));
        CHECK(b.roll == Approx(a.roll).epsilon(0.001));
    }
    const Pose up = with_angles({}, {40, 90, 0});
    const Pose again = with_angles({}, angles(up));
    CHECK(length(up.rotate({1, 0, 0}) - again.rotate({1, 0, 0})) < 0.01f);
    const Pose s = snapped(with_angles({0.1012f, -0.3f, 0.0988f}, {31, 2, -1}));
    CHECK(s.p.x == Approx(0.1f));
    CHECK(s.p.z == Approx(0.1f));
    CHECK(angles(s).yaw == Approx(30).epsilon(0.001));
}

TEST_CASE("saved profiles read back the same") {
    for (const char* name : {"templates/hotas.json", "templates/xbox.json", "templates/hosas.json", "examples/EVERSPACE-2/ES2.json", "examples/EVERSPACE-2/ES2-xbox.json"}) {
        CAPTURE(name);
        const Profile a = parse_profile(read_json(kRoot / name));
        const Profile b = parse_profile(nlohmann::json::parse(to_text(a), nullptr, true, true));
        REQUIRE(a.controls.size() == b.controls.size());
        for (size_t i = 0; i < a.controls.size(); ++i) {
            CHECK(a.controls[i].id == b.controls[i].id);
            CHECK(a.controls[i].params == b.controls[i].params);
            CHECK(length(a.controls[i].pose.p - b.controls[i].pose.p) < 1e-4f);
            CHECK(length(a.controls[i].pose.rotate({1, 2, 3}) - b.controls[i].pose.rotate({1, 2, 3})) < 1e-3f);
        }
        CHECK(length(a.color - b.color) < 0.01f);
        CHECK(a.opacity == Approx(b.opacity));
        REQUIRE(a.bindings.size() == b.bindings.size());
        for (size_t i = 0; i < a.bindings.size(); ++i) {
            CHECK(a.bindings[i].target == b.bindings[i].target);
            CHECK(a.bindings[i].part == b.bindings[i].part);
            CHECK(a.bindings[i].invert == b.bindings[i].invert);
        }
        CHECK(to_text(a) == to_text(b));
    }
}

TEST_CASE("moving a control with the grip, and taking it back") {
    Rig r;
    r.tap("Arrange controls");
    CHECK(r.cockpit->editing());
    const auto& i = r.cockpit->instances()[1];
    REQUIRE(i.id == "stick");
    const Vec3 before = i.pose.p;
    r.hands[1].state.palm = translation(r.cockpit->world(i).apply(i.type.center));
    r.step();
    r.hands[1].grip = 1;
    r.step();
    CHECK(r.cockpit->held_by(1) < 0);  // moved, not used
    r.hands[1].state.palm.p = r.hands[1].state.palm.p + Vec3{0.1f, 0.02f, 0};
    r.step();
    r.hands[1].grip = 0;
    r.step(2);
    CHECK(r.control("stick").pose.p.x == Approx(before.x + 0.1f).epsilon(0.01));
    CHECK(r.control("stick").pose.p.y == Approx(before.y + 0.02f).epsilon(0.01));
    CHECK(r.editor->unsaved());
    CHECK(r.shows("Joystick stick"));  // its page has opened
    r.hands[1] = idle();
    r.tap("Undo");
    CHECK(r.control("stick").pose.p.x == Approx(before.x));
    CHECK(r.cockpit->instances()[1].pose.p.x == Approx(before.x));
}

TEST_CASE("adding, copying and removing") {
    Rig r;
    const size_t controls = r.start.controls.size(), bindings = r.start.bindings.size();
    r.tap("Add a control");
    r.pick("Joystick, on the desk");
    REQUIRE(r.editor->profile().controls.size() == controls + 1);
    // The first device has no axes left: the new stick goes to the second one as a whole, with the usual axes.
    CHECK(user_of(r.editor->profile(), "vjoy:2:axis:X") == "stick2.x");
    CHECK(user_of(r.editor->profile(), "vjoy:2:axis:Z") == "stick2.twist");
    CHECK(user_of(r.editor->profile(), "vjoy:2:axis:RY") == "stick2.mini_y");
    std::map<std::string, int> uses;
    for (const Binding& b : r.editor->profile().bindings) ++uses[b.target];
    for (const auto& [target, n] : uses) CHECK_MESSAGE(n == 1, target);
    r.tap("Copy");
    CHECK(r.editor->profile().controls.size() == controls + 2);
    r.tap("Delete");
    r.tap("Undo");
    r.tap("Undo");
    r.tap("Undo");
    CHECK(r.editor->profile().controls.size() == controls);
    CHECK(r.editor->profile().bindings.size() == bindings);
}

TEST_CASE("a control put in place of a deleted one takes over its bindings") {
    const auto of = [](const Rig& r, const std::string& id) {
        std::map<std::string, std::string> all;
        for (const Binding& b : r.editor->profile().bindings)
            if (b.channel.rfind(id + ".", 0) == 0) all[b.channel.substr(id.size())] = b.target;
        return all;
    };
    const auto count = [](const Rig& r) { return r.editor->profile().bindings.size(); };
    const auto open = [](Rig& r) { r.cockpit->select(0), r.step(), r.tap("Control"); };  // the page of the throttle

    SUBCASE("deleted first") {
        Rig r;
        r.editor->adjust([](Profile& p) { p.controls[0].params["mode"] = "one-sided", p.controls[0].params["size"] = 0.8; });
        const auto before = of(r, "throttle");
        const size_t all = count(r);
        open(r);
        r.tap("Delete");
        CHECK(of(r, "throttle").empty());
        r.tap("Cockpit");
        r.tap("Add a control");
        r.pick("Throttle, upright grip");
        CHECK(of(r, "throttle") == before);
        CHECK(count(r) == all);
        CHECK(r.control("throttle").params.value("mode", "") == "one-sided");
        CHECK_FALSE(r.control("throttle").params.contains("size"));
        r.tap("Cockpit");
        r.tap("Add a control");
        r.pick("Throttle, upright grip");  // the next one is an ordinary new one
        CHECK(r.editor->profile().controls.back().id == "throttle2");
        for (const auto& [channel, target] : of(r, "throttle2"))
            for (const auto& [c, t] : before) CHECK(t != target);
    }
    SUBCASE("deleting that was undone gives nothing away") {
        Rig r;
        const auto before = of(r, "throttle");
        open(r);
        r.tap("Delete");
        r.tap("Undo");
        r.tap("Cockpit");
        r.tap("Add a control");
        r.pick("Throttle, upright grip");
        CHECK(of(r, "throttle") == before);
        CHECK(of(r, "throttle2").at(".value") != before.at(".value"));
    }
    SUBCASE("added first: asks") {
        for (const bool hand_over : {true, false}) {
            CAPTURE(hand_over);
            Rig r;
            const auto before = of(r, "throttle");
            r.tap("Add a control");
            r.pick("Throttle, upright grip");
            r.tap("Properties");
            r.tap("hand on top");
            const auto given = of(r, "throttle2");
            open(r);
            r.tap("Delete");
            CHECK(r.editor->profile().controls.size() == r.start.controls.size() + 1);
            r.tap(hand_over ? "Hand over, delete" : "Only delete");
            CHECK(r.editor->profile().controls.size() == r.start.controls.size());
            CHECK(r.control("throttle2").type == "throttle_flat");
            CHECK(of(r, "throttle2") == (hand_over ? before : given));
            if (hand_over) CHECK(r.control("throttle2").params.value("ministick", "axis") == r.start.controls[0].params.value("ministick", "axis"));
            r.tap("Undo");
            CHECK(of(r, "throttle") == before);
            CHECK(of(r, "throttle2") == given);
        }
    }
    SUBCASE("added first and already bound by the player: does not ask") {
        Rig r;
        r.tap("Add a control");
        r.pick("Throttle, upright grip");
        r.editor->adjust([](Profile& p) { p.bindings.back().target = "key:G"; });
        open(r);
        r.tap("Delete");
        CHECK(r.editor->profile().controls.size() == r.start.controls.size());
    }
}

TEST_CASE("what depended on a deleted control comes back with its successor, taken targets do not") {
    const auto types = load_control_types(kRoot / "assets/controls");
    Profile p;
    p.controls = {{"kind", "selector_dial", {}, {{"positions", 2}, {"marks", {"A", "B"}}, {"label", "KIND"}}}, {"step", "toggle", {}, {}}, {"other", "button_round", {}, {}}};
    p.bindings = {{"kind.press_1", "vjoy:1:button:1"}, {"kind.press_2", "vjoy:1:button:2"}, {"step.up", "key:H", false, 0, "kind.pos_1"}, {"step.up", "key:Y", false, 0, "kind.pos_2"}};
    const Removed gone = remove_control(p, 0);
    CHECK(p.bindings.empty());
    p.bindings = {{"other.press", "vjoy:1:button:2"}};  // somebody has it now
    p.controls.push_back({"dial", "selector_dial", {}, {}});
    REQUIRE(take_over(p, 2, gone, {{"label", "NEW"}}, types));
    CHECK(p.bindings.size() == 4);
    CHECK(user_of(p, "vjoy:1:button:1") == "dial.press_1");
    CHECK(user_of(p, "vjoy:1:button:2") == "other.press");
    CHECK(p.bindings.back().when == "dial.pos_2");
    CHECK(p.controls[2].params.at("positions") == 2);
    CHECK(p.controls[2].params.at("label") == "NEW");
    const Profile before = p;
    CHECK_FALSE(take_over(p, 1, gone, nlohmann::json::object(), types));  // a button is no rotary switch
    CHECK(p.bindings == before.bindings);
}

TEST_CASE("binding a button to another target") {
    Rig r;
    r.tap("Control");
    r.tap("Joystick stick");
    r.tap("Bindings");
    r.tap("Trigger: vJoy 1 button 1");
    r.tap("Joystick button");
    CHECK(r.shows("Bound to this"));
    r.tap("First free one");
    CHECK(r.shows("Free"));
    r.tap("Bind");
    CHECK(r.shows("vJoy 1 button 24"));
    CHECK(user_of(r.editor->profile(), "vjoy:1:button:1").empty());

    r.tap("Key");
    r.tap("Ctrl");
    r.tap("G");
    CHECK(user_of(r.editor->profile(), "key:Ctrl+G") == "stick.trigger");

    // Only this one reaches the game while it is being bound there.
    const size_t all = r.editor->bindings().size();
    r.tap("Send a signal in 3 s");
    CHECK(r.editor->bindings().size() == 1);
    CHECK(r.editor->channels().at("stick.trigger").value == 0);
    bool pressed = false;
    for (int i = 0; i < 300; ++i) {
        r.step();
        pressed = pressed || r.editor->channels().at("stick.trigger").value == 1;
    }
    CHECK(pressed);
    r.step(150);
    CHECK(r.editor->bindings().size() == all);
    CHECK(r.editor->channels().at("stick.trigger").value == 0);
    r.tap("Send only this to the game");
    CHECK(r.editor->bindings().size() == 1);
    r.tap("← Back");
    CHECK(r.editor->bindings().size() == all);
}

TEST_CASE("every key in the list exists") {
    Rig r;
    for (const std::string& k : kKeyNames) {
        Profile p = r.start;
        p.controls = {{"keyboard", "keyboard_basic", {}, {{"rows", {{k}}}}}};
        CHECK_NOTHROW(Cockpit(p, r.cockpit->types()));
    }
}

TEST_CASE("settings rebuild the control, bad files change nothing") {
    Rig r;
    r.cockpit->select(1);
    r.step();
    r.tap("Control");
    r.tap("Properties");
    r.tap("hat");
    CHECK(r.control("stick").params.at("ministick") == "hat");
    r.tap("← Back");
    r.tap("Bindings");
    CHECK(r.shows("Hat up"));
    CHECK_FALSE(r.shows("Thumbstick: sideways"));

    Profile broken = r.editor->profile();
    broken.controls[0].type = "nonsense";
    const size_t n = r.cockpit->instances().size();
    CHECK_THROWS(r.cockpit->apply(broken));
    CHECK(r.cockpit->instances().size() == n);
    CHECK(r.cockpit->instances()[0].control);
}

TEST_CASE("curves: every axis on its own, tried without leaving the page") {
    Rig r;
    r.cockpit->select(1);
    r.step();
    r.tap("Control");
    r.tap("Sensitivity");
    const auto response = [&](const std::string& key) {
        for (const Tunable& t : r.cockpit->instances()[1].control->tunables())
            if (t.key == key) return t.response;
        throw std::runtime_error("no " + key);
    };
    CHECK(r.shows("6%"));
    r.tap("Pitch");
    const auto plus = [&](int row) {  // the buttons are all called the same
        const auto& pads = r.editor->menu().pads();
        const Vec3 at = pads[r.editor->menu().pad_of("Reset")].center;
        for (size_t i = 0; i < pads.size(); ++i)
            if (std::fabs(pads[i].center.z - (at.z - (6 - row) * Menu::kRow)) < 0.001f && pads[i].center.x > at.x + 0.05f) return r.tap_pad(static_cast<int>(i));
        FAIL("no such button");
    };
    plus(2);
    plus(5);
    plus(5);
    CHECK(response("y").deadzone == Approx(0.08f));
    CHECK(response("y").out_min == Approx(0.04f));
    CHECK(response("y").curve == Approx(1.5f));
    CHECK(response("x").deadzone == Approx(0.06f));
    CHECK(r.control("stick").params.at("response").at("y").at("deadzone") == 0.08);

    r.tap("To all axes");
    CHECK(response("twist").out_min == Approx(0.04f));
    CHECK(response("mini").out_min == 0);
    r.tap("Reset");
    CHECK(response("y").out_min == 0);
    CHECK(response("x").out_min == Approx(0.04f));

    // The stick answers while its page stays open.
    r.editor->pin(translation({0, 2, -0.4f}));
    const auto& stick = r.cockpit->instances()[1];
    r.hands[1].state.palm = r.cockpit->world(stick) * translation(stick.control->grip().center);
    r.step();
    r.hands[1].grip = 1;
    r.step();
    REQUIRE(r.cockpit->held_by(1) == 1);
    r.hands[1].state.palm = r.hands[1].state.palm * rotation({1, 0, 0}, 10);
    r.step();
    CHECK(r.shows("Dead zone"));
    const auto spots = [&] {  // on the graph
        Decoration d;
        r.editor->menu().decorate(d);
        return std::count_if(d.blocks.begin(), d.blocks.end(), [](const Block& b) { return b.active && b.pad < 0; });
    };
    CHECK(spots() == 1);
    CHECK(r.editor->channels().at("stick.y").value > 0.1f);

    // It survives saving.
    const Profile again = parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true));
    CHECK(again.controls[1].params == r.control("stick").params);
}

TEST_CASE("curves are only offered where there is an axis, bad ones are refused") {
    Rig r;
    CHECK(make_control("button", r.cockpit->types().at("button_round").params)->tunables().empty());
    nlohmann::json p = r.cockpit->types().at("stick_basic").params;
    p["response"] = {{"x", {{"curve", 0}}}};
    CHECK_THROWS(make_control("stick", p));
    p["response"] = {{"x", {{"deadzone", 1}}}};
    CHECK_THROWS(make_control("stick", p));
    p.erase("response");
    p["deadzone"] = 0.2;  // files from before
    CHECK(make_control("stick", p)->tunables()[2].response.deadzone == Approx(0.2f));
}

TEST_CASE("lever: a wide middle") {
    auto l = make_control("lever", {{"travel", {0, 0, -0.2}}, {"middle_zone", 0.2}, {"grip", {{"center", {0, 0, 0}}, {"radius", 0.1}}}});
    HandState h;
    l->grab(h);
    const auto at = [&](float value) {
        h.palm.p.z = -0.2f * value;
        l->hold(h);
        Channels c;
        l->publish("l", c);
        return c.at("l.value").value;
    };
    CHECK(at(0.45f) == Approx(0.5f));
    CHECK(at(0.59f) == Approx(0.5f));
    CHECK(at(0.8f) == Approx(0.75f));
    CHECK(at(1) == 1);
    CHECK(at(0) == 0);
}

TEST_CASE("one throttle is put for the other and keeps its place, settings and bindings") {
    Rig r;
    r.tap("Control");
    r.tap("Throttle throttle");
    r.tap("Properties");
    r.tap("one-sided");
    const Placement before = r.control("throttle");
    const size_t bindings = r.editor->profile().bindings.size();
    r.tap("hand on top");
    CHECK(r.control("throttle").type == "throttle_flat");
    CHECK(r.control("throttle").pose == before.pose);
    CHECK(r.control("throttle").params == before.params);
    CHECK(r.editor->profile().bindings.size() == bindings);
    CHECK(r.cockpit->channels().count("throttle.value") == 1);
    r.tap("Undo");
    CHECK(r.control("throttle").type == "throttle_basic");

    const auto types = load_control_types(kRoot / "assets/controls");
    CHECK(models_of("stick_basic", types) == std::vector<std::string>{"stick_basic", "stick_center"});
    CHECK(models_of("stick_center", types).size() == 2);
    CHECK(family_of("stick_center", types) == "stick_basic");
    CHECK(models_of("keyboard_basic", types).size() == 1);
}

TEST_CASE("a joystick becomes one from the floor and the hand finds it in the same place") {
    Rig r;
    r.tap("Control");
    r.tap("Joystick stick");
    r.tap("Properties");
    const auto grip = [&] {
        for (const auto& i : r.cockpit->instances())
            if (i.id == "stick") return i.pose.apply(i.control->grip().center);
        return Vec3{};
    };
    const Vec3 before = grip();
    r.tap("from the floor");
    CHECK(r.control("stick").type == "stick_center");
    CHECK(length(grip() - before) < 0.001f);
    r.tap("on the desk");
    CHECK(r.control("stick").type == "stick_basic");
    CHECK(length(grip() - before) < 0.001f);

    r.tap("Cockpit");
    r.tap("Add a control");
    for (const char* model : {"Joystick, on the desk", "Joystick, from the floor", "Yoke"}) CHECK(r.editor->menu().pad_of(model) >= 0);
    CHECK(r.editor->menu().pad_of("Slider") < 0);
    r.tap("Dials, sliders");
    CHECK(r.editor->menu().pad_of("Slider") >= 0);
    CHECK(r.editor->menu().pad_of("Yoke") < 0);
}

TEST_CASE("every control can be added from the menu, with its picture") {
    Rig r;
    r.tap("Cockpit");
    r.tap("Add a control");
    std::set<std::string> seen;
    for (const auto& [section, title] : sections()) {
        CAPTURE(title);
        r.tap(title);
        for (int again = 0; again < 2; ++again) {
            Decoration d;
            r.editor->menu().decorate(d);
            for (const Miniature& m : d.miniatures)
                if (m.half_x > 0.015f) seen.insert(m.type);  // a tile, not the sign of a section
            r.scroll_down();
        }
    }
    CHECK(seen.size() == r.cockpit->types().size());
}

TEST_CASE("the size of a control and of a panel is changed in the menu") {
    Rig r;
    r.tap("Control");
    r.tap("Joystick stick");
    r.tap("Look and size: as all");
    CHECK(r.shows("100%"));
    r.tap("-");  // the first one on the page
    r.tap("-");
    CHECK(r.control("stick").params.at("size").get<float>() == Approx(0.8f));
    CHECK(r.shows("80%"));
    for (int i = 0; i < 9; ++i) r.tap("-");
    CHECK(r.shows("60%"));
    for (int i = 0; i < 4; ++i) r.tap("+");
    CHECK_FALSE(r.control("stick").params.contains("size"));
    for (int i = 0; i < 9; ++i) r.tap("+");
    CHECK(r.shows("130%"));  // it has a handle
    CHECK(parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true)).controls[0].params == r.editor->profile().controls[0].params);
}

TEST_CASE("a window and a panel are stretched with two hands, and the profile keeps it") {
    Rig r;
    r.editor->offer_windows([] { return std::vector<WindowName>{"a.exe"}; });
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Desktop window");
    const std::string id = r.editor->profile().controls.back().id;
    const int n = static_cast<int>(r.cockpit->instances().size()) - 1;
    REQUIRE(r.cockpit->editing());
    const auto both = [&](float stretch, float grip) {
        const auto& i = r.cockpit->instances()[n];
        static Pose at;
        static float x = 0;
        if (grip == 0 && stretch == 1) at = rigid(r.cockpit->world(i)), x = i.board->half_x;
        for (int hand = 0; hand < 2; ++hand) {
            HandFrame& h = r.hands[hand];
            h.state.palm = h.aim = translation(at.apply({(hand ? x : -x) * stretch, 0, 0}));
            h.fingertip = h.state.palm.p;
            h.grip = grip;
        }
        r.step(2);
    };
    both(1, 0), both(1, 1), both(1.6f, 1), both(1.6f, 0);
    CHECK(r.control(id).params.at("width").get<float>() == Approx(0.8f));
    CHECK_FALSE(r.control(id).params.contains("size"));
    CHECK(r.cockpit->instances()[n].size == 1);
    CHECK(r.cockpit->instances()[n].control->screen()->half_x == Approx(0.4f));
}

TEST_CASE("gloves have a transparency of their own, free and on a handle") {
    Rig r;
    r.editor->offer(load_gloves(kRoot / "assets/gloves"), materials());
    r.tap("Look");
    r.tap("Gloves: Neutral");
    CHECK(r.shows("auto"));
    r.tap("+");  // of the free hand
    r.tap("+");
    CHECK(r.shows("20%"));
    REQUIRE(r.editor->profile().glove_opacity);
    CHECK(*r.editor->profile().glove_opacity == Approx(0.8f));
    CHECK_FALSE(r.editor->profile().glove_opacity_held);
    r.editor->adjust([](Profile& p) { p.glove_opacity_held = 0.0f; });
    r.step();
    const Profile again = parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true));
    CHECK((again.glove_opacity == r.editor->profile().glove_opacity && again.glove_opacity_held == 0.0f));
    r.tap("Auto");
    CHECK_FALSE(r.editor->profile().glove_opacity);
    auto j = nlohmann::json::parse(to_text(again), nullptr, true, true);
    j["glove_opacity_held"] = 2;
    CHECK_THROWS(parse_profile(j));
}

TEST_CASE("a new profile looks like the one before it") {
    Rig r;
    r.editor->adjust([](Profile& p) { p.cover.style = Style::Metal, p.cover.material = "carbon", p.gloves = "tactical", p.watch = Wrist::Left; });
    r.step();
    r.tap("Save");
    r.tap("Profile");
    r.tap("New, empty");
    const Profile& p = r.editor->profile();
    CHECK(p.controls.empty());
    CHECK((p.cover.style == Style::Metal && p.cover.material == "carbon" && p.gloves == "tactical" && p.watch == Wrist::Left));
}

TEST_CASE("names are typed in the menu") {
    init_languages(kRoot / "assets/lang", "en");
    Rig r;
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Button");
    const std::string button = r.editor->profile().controls.back().id, before = r.control(button).params.at("label");
    r.tap("Rename");
    r.tap("Erase all");
    CHECK_FALSE(r.control(button).params.contains("label"));
    for (const char* key : {"G", "E", "Space", "2"}) r.tap(key);
    CHECK(r.control(button).params.at("label") == "GE 2");
    r.tap("Erase");
    r.tap("Erase");
    r.tap("Русский");
    r.tap("Ж");
    CHECK(r.control(button).params.at("label") == "GEЖ");
    r.tap("Erase");  // a whole letter, not half of it
    CHECK(r.control(button).params.at("label") == "GE");
    r.tap("Undo");  // all that was typed
    CHECK(r.control(button).params.at("label") == before);
    r.tap("English");
    for (int i = 0; i < 20; ++i)
        if (r.editor->menu().pad_of("W") >= 0) r.tap("W");
    CHECK(r.control(button).params.at("label").get<std::string>().size() == 16);

    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Rotary switch");
    const std::string dial = r.editor->profile().controls.back().id;
    r.tap("Rename");
    r.tap("→");
    r.tap("→");
    CHECK(r.shows("Mark 2: _"));
    r.tap("A");
    CHECK(r.control(dial).params.at("marks") == nlohmann::json{"", "A"});  // the first one shows its number
    r.tap("←");
    r.tap("←");
    r.tap("←");
    CHECK(r.shows("Mark 4: _"));

    // A stick has no name plate, but it is called so in the menu.
    r.tap("Control");
    r.cockpit->select(0);
    r.step();
    r.tap("Rename");
    CHECK(r.shows("Seen only in the menu"));
    r.tap("Q");
    r.tap("Save");
    CHECK(parse_profile(read_json(r.editor->file())).controls[0].params.at("label") == "Q");
}

TEST_CASE("what a button does can depend on a rotary switch") {
    Rig r;
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Rotary switch");
    const std::string dial = r.editor->profile().controls.back().id;
    r.tap("Rename");
    r.tap("Erase all");
    for (const char* key : {"T", "O"}) r.tap(key);
    r.tap("→");
    r.tap("A");
    r.tap("→");
    r.tap("B");
    for (int i = 0; i < static_cast<int>(r.editor->profile().controls.size()); ++i)
        if (r.editor->profile().controls[i].id == "stick") r.cockpit->select(i);
    r.tap("Control");
    r.tap("Bindings");
    const auto bound = [&](const std::string& when) {
        std::string s;
        for (const Binding& b : r.editor->profile().bindings)
            if (b.channel == "stick.lower" && b.when == when) s += b.target;
        return s;
    };
    const std::string before = bound("");
    REQUIRE_FALSE(before.empty());
    r.tap("Button A/X: " + target_name(before));
    r.tap("Remove the binding");
    CHECK(bound("").empty());
    r.tap("Always");
    r.tap("A");
    CHECK(r.shows("When TO: A"));
    r.tap("Key");
    r.tap("H");
    CHECK(bound(dial + ".pos_1") == "key:H");
    r.tap("When TO: A");
    CHECK(r.shows("A: Key H"));
    r.tap("B");
    r.tap("Key");
    r.tap("Y");
    CHECK(bound(dial + ".pos_1") == "key:H");
    CHECK(bound(dial + ".pos_2") == "key:Y");
    r.tap("Send only this to the game");  // wherever the switch stands
    REQUIRE(r.editor->bindings().size() == 1);
    CHECK((r.editor->bindings()[0].target == "key:Y" && r.editor->bindings()[0].when.empty()));
    r.tap("← Back");
    CHECK(r.editor->bindings().size() > 1);
    r.tap("Button A/X: by TO");
    CHECK(r.shows("When TO: A"));  // where it stands

    // The switch cannot be deleted unawares.
    r.cockpit->select(static_cast<int>(r.editor->profile().controls.size()) - 1);
    r.tap("Control");
    const size_t controls = r.editor->profile().controls.size();
    r.tap("Bindings");
    CHECK(r.shows("A, press"));
    r.tap("← Back");
    r.tap("Delete");
    CHECK(r.shows("Actions that depend on it: 2"));
    CHECK(r.editor->profile().controls.size() == controls);
    r.tap("Cancel");
    r.tap("Delete");
    r.tap("Delete");
    CHECK(r.editor->profile().controls.size() == controls - 1);
    CHECK(bound(dial + ".pos_1").empty());
    r.tap("Undo");
    CHECK(bound(dial + ".pos_1") == "key:H");
}

TEST_CASE("a profile is renamed and deleted in the menu") {
    Rig r;
    std::filesystem::copy_file(r.folder / "hotas.json", r.folder / "hotas.json.bak");
    r.editor->set_game("Game.exe", false);
    r.editor->keep_for_game(true);
    r.step();
    r.tap("Profile");
    r.tap("Rename");
    r.tap("Erase all");
    CHECK(r.editor->file_name() == "hotas");  // not before it is confirmed
    for (const char* key : {"X", "B", "O", "X"}) r.tap(key);
    r.tap("Rename");
    CHECK(r.editor->file_name() == "hotas");  // XBOX is xbox, which is taken
    CHECK(r.editor->message().find("already") != std::string::npos);
    r.tap("Erase");
    r.tap("Русский");
    r.tap("Ж");
    r.tap("Rename");
    CHECK(r.editor->file_name() == "XBOЖ");
    CHECK(r.editor->profile().name == "XBOЖ");
    CHECK(r.editor->kept_for_game());
    CHECK_FALSE(std::filesystem::exists(r.folder / "hotas.json"));
    CHECK_FALSE(std::filesystem::exists(r.folder / "hotas.json.bak"));
    CHECK(std::filesystem::exists(r.folder / utf8_path("XBOЖ.json.bak")));
    CHECK(parse_profile(read_json(r.editor->file())).name == "XBOЖ");
    CHECK(Memory::load(r.folder / "user.memory").profile == "XBOЖ");

    Library library(r.folder, {}, r.folder / "user.memory");
    for (const char* bad : {"", "a/b", "what?", "CON", "com1", "end.", " x"}) CHECK_THROWS(library.rename("xbox", bad));
    CHECK(std::filesystem::exists(r.folder / "xbox.json"));

    r.tap("Delete");
    r.tap("Cancel");
    CHECK(r.editor->file_name() == "XBOЖ");
    r.tap("Delete");
    r.tap("Delete");
    CHECK(r.editor->file_name() == "xbox");
    CHECK_FALSE(r.editor->kept_for_game());
    CHECK(std::filesystem::exists(r.folder / "deleted" / utf8_path("XBOЖ.json")));
    CHECK_FALSE(std::filesystem::exists(r.folder / utf8_path("XBOЖ.json")));
    CHECK(r.editor->menu().pad_of("Delete") < 0);  // the last one stays
}

TEST_CASE("the mode of the throttle") {
    Rig r("xbox");
    r.tap("Control");
    r.tap("Throttle throttle");
    r.tap("Properties");
    CHECK_FALSE(r.shows("Detent at, %"));
    r.tap("one-sided");
    CHECK(r.shows("Detent at, %"));
    CHECK(r.cockpit->channels().at("throttle.value").value == 0);  // not the middle, where the profile had put it
    r.tap("two-sided");
    CHECK(r.cockpit->channels().at("throttle.value").value == 0.5f);
}

TEST_CASE("unchanged controls keep their state when the profile changes") {
    Rig r;
    const auto value = [&] { return r.cockpit->channels().at("throttle.value").value; };
    const auto& i = r.cockpit->instances()[0];
    REQUIRE(i.id == "throttle");
    r.hands[0].state.palm = r.cockpit->world(i) * translation(i.control->grip().center);
    r.step();
    r.hands[0].grip = 1;
    r.step();
    r.hands[0].state.palm.p.z -= 0.08f;
    r.step();
    r.hands[0] = idle();
    r.step();
    const float before = value();
    CHECK(before > 0.3f);
    r.tap("Cockpit");  // the menu shows what was used last
    r.tap("Add a control");
    r.pick("Toggle switch");
    CHECK(value() == before);
}

TEST_CASE("profiles: save, save as, switch") {
    Rig r;
    r.tap("Add a control");
    r.pick("Button");
    r.tap("Profile");
    r.tap("xbox");
    CHECK(r.shows("Save first"));
    CHECK(r.editor->file().stem() == "hotas");
    r.tap("Save a copy");
    CHECK(r.editor->file().stem() == "hotas-2");
    CHECK_FALSE(r.editor->unsaved());
    CHECK(parse_profile(read_json(r.folder / "hotas-2.json")).controls.size() == r.start.controls.size() + 1);
    CHECK(parse_profile(read_json(r.folder / "hotas.json")).controls.size() == r.start.controls.size());
    r.tap("xbox");
    CHECK(r.editor->file().stem() == "xbox");
    CHECK(r.cockpit->instances().size() == 2);
    r.tap("Add a control");
    r.pick("Button");
    CHECK(r.shows("Bind its actions yourself"));  // a gamepad game does not see joysticks
    r.tap("Save");
    CHECK(std::filesystem::exists(r.folder / "xbox.json.bak"));
}

TEST_CASE("the menu is carried by its bar and stays where it is let go") {
    for (const bool editing : {false, true}) {
        CAPTURE(editing);
        Rig r;
        r.cockpit->set_editing(editing);
        r.head.p = {0, 2.1f, 0};
        const auto bar = [&] { return r.cockpit->menu_pose().apply(Menu::kCarry); };
        const Vec3 start = bar();
        const auto count = r.editor->profile().controls.size();
        r.hands[1].state.palm.p = start + Vec3{0.02f, 0, 0.03f};
        r.step(3);
        CHECK(r.cockpit->menu_bar_near());
        CHECK_FALSE(r.cockpit->menu_carried());
        CHECK(length(bar() - start) < 1e-4f);
        r.hands[1].grip = 1;
        r.step(3);
        REQUIRE(r.cockpit->menu_carried());
        CHECK(length(bar() - start) < 1e-3f);  // does not jump
        r.hands[1].state.palm.p = r.hands[1].state.palm.p + Vec3{0.3f, -0.1f, 0.05f};
        r.step(20);
        const Pose now = r.cockpit->menu_pose();
        CHECK(length(bar() - start - Vec3{0.3f, -0.1f, 0.05f}) < 1e-3f);
        const Vec3 to_eyes = r.head.p - now.p;
        CHECK(dot(now.rotate({0, 1, 0}), to_eyes) / length(to_eyes) > 0.999f);
        r.hands[1] = idle();
        r.step(5);
        CHECK_FALSE(r.cockpit->menu_carried());
        CHECK(length(r.cockpit->menu_pose().p - now.p) < 1e-4f);
        CHECK(r.editor->profile().controls.size() == count);
        CHECK_FALSE(r.editor->unsaved());
        r.tap("Look");  // still works there
        CHECK(r.shows("Gloves"));
    }
}

TEST_CASE("the menu opens by the button on the wrist") {
    Rig r;
    Editor e(*r.cockpit, r.start, r.folder / "hotas.json", {}, r.folder / "user.memory");
    const Pose head = translation({0, 1.6f, 0});
    Pose hand;
    const auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            r.cockpit->update(r.hands, kDt);
            e.update(head, true, hand, kDt);
        }
    };
    const auto button = [&] { return r.cockpit->menu() == &e.wrist_button(); };
    const auto poke = [&] {
        const Pose at = r.cockpit->menu_pose();
        for (const float height : {0.02f, -0.004f, 0.02f}) {
            r.hands[1].fingertip = at.apply({0, height, 0});
            run(1);
        }
        r.hands[1] = idle();
        run(1);
    };
    const Vec3 at{-0.2f, 1.1f, -0.35f};
    const Pose resting = translation(at), down = translation(at) * rotation({0, 0, 1}, -90), turned = translation(at) * rotation({0, 0, 1}, 80);
    for (const Pose& p : {resting, down}) {
        hand = p;
        run(200);
        CHECK(r.cockpit->menu() == nullptr);
    }
    hand = turned;
    run(5);
    CHECK_FALSE(button());  // not at once
    run(200);
    CHECK(button());
    CHECK_FALSE(e.open());  // however long the palm is up
    CHECK_FALSE(r.cockpit->hidden_from_game(1));

    // Pointing at it does nothing.
    const Pose pad = r.cockpit->menu_pose();
    r.hands[1].aim = pad * translation({0, 0.3f, 0}) * rotation({1, 0, 0}, -90);
    run(1);
    r.hands[1].state.trigger = 1;
    run(2);
    CHECK_FALSE(e.open());
    r.hands[1] = idle();
    run(1);

    poke();
    REQUIRE(e.open());
    const Pose p = r.cockpit->menu_pose();
    CHECK(dot(p.rotate({0, 1, 0}), head.p - p.p) > 0.9f * length(head.p - p.p));
    CHECK(p.rotate({0, 0, -1}).y > 0.3f);
    hand = resting;
    run(200);
    CHECK(e.open());  // stays where it is, without the hand
    CHECK(length(r.cockpit->menu_pose().p - p.p) < 1e-5f);

    // Taking the stick closes it.
    const auto& stick = r.cockpit->instances()[1];
    r.hands[1].state.palm = r.cockpit->world(stick) * translation(stick.control->grip().center);
    run(1);
    r.hands[1].grip = 1;
    run(2);
    CHECK_FALSE(e.open());
    r.hands[1] = idle();
    run(1);

    // So does the cross.
    hand = turned;
    run(60);
    poke();
    REQUIRE(e.open());
    const Vec3 cross = r.cockpit->menu_pose().apply(e.menu().pads()[e.menu().pad_of("×")].center);
    for (const float height : {0.02f, -0.004f}) {
        r.hands[1].fingertip = cross + r.cockpit->menu_pose().rotate({0, height, 0});
        run(1);
    }
    CHECK_FALSE(e.open());
}

TEST_CASE("pressing between menu buttons does not reach what is behind") {
    Rig r;
    r.tap("Arrange controls");
    r.cockpit->select(-1);
    // Straight through a corner of the sheet, which has no button, at the stick.
    const Vec3 corner = r.cockpit->menu_pose().apply({Menu::kWidth / 2 - 0.002f, 0, 0});
    const auto& i = r.cockpit->instances()[1];
    const Vec3 target = r.cockpit->world(i).apply(i.type.center);
    const Vec3 d = corner - target, z = d * (1 / length(d));
    Vec3 x{z.y, -z.x, 0};
    x = x * (1 / length(x));
    const Vec3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
    r.hands[1].aim = {{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}, corner + z * 0.3f};
    r.step();
    r.hands[1].state.trigger = 1;
    r.step();
    CHECK(r.cockpit->selected() == -1);
    // Without the menu in the way the same click selects.
    r.hands[1].state.trigger = 0;
    r.step();
    r.hands[1].aim.p = corner + z * -0.05f;
    r.step();
    r.hands[1].state.trigger = 1;
    r.step();
    CHECK(r.cockpit->selected() == 1);
}

TEST_CASE("a profile for every game") {
    Rig r;
    const auto pinned = [&] { return Memory::load(r.folder / "user.memory").games; };
    r.editor->set_game("ES2-Win64-Shipping.exe", true);
    CHECK(r.editor->file().stem() == "hotas");  // nothing is kept for it yet
    r.tap("Profile");
    r.tap("Copy for ES2");
    CHECK(r.editor->file().stem() == "ES2");
    CHECK(pinned().at("ES2-Win64-Shipping.exe") == "ES2");
    r.editor->set_game("Other.exe", true);
    CHECK(r.editor->file().stem() == "ES2");
    r.tap("xbox");
    r.tap("Profile");
    r.tap("Keep for Other");
    r.editor->set_game("", true);
    CHECK(r.editor->file().stem() == "xbox");  // quitting a game changes nothing
    r.editor->set_game("ES2-Win64-Shipping.exe", false);
    CHECK(r.editor->file().stem() == "xbox");  // --profile was given
    r.editor->set_game("", true);
    r.editor->set_game("ES2-Win64-Shipping.exe", true);
    CHECK(r.editor->file().stem() == "ES2");
    CHECK(r.cockpit->instances().size() == r.start.controls.size());
    CHECK(Memory::load(r.folder / "user.memory").profile == "ES2");

    // Unsaved work is not thrown away.
    r.step();
    r.tap("Add a control");
    r.pick("Throttle, upright grip");
    r.editor->set_game("Other.exe", true);
    CHECK(r.editor->file().stem() == "ES2");
    CHECK(r.editor->unsaved());
}

TEST_CASE("a profile names its game, the player may decide otherwise") {
    Rig r;
    Profile own = r.start;
    own.name = "Own";
    own.games = {"Own.exe", "OwnDemo.exe"};
    write_file(r.folder / "own.json", to_text(own));
    CHECK(parse_profile(read_json(r.folder / "own.json")).games == own.games);

    Editor& e = *r.editor;
    e.set_game("Own.exe", true);
    CHECK(e.file().filename() == "own.json");
    r.tap("Profile");
    CHECK(r.shows("own (Own, OwnDemo)"));
    r.tap("Kept for Own");
    CHECK(r.shows("Keep for Own"));
    e.set_game("", true);
    r.tap("xbox");
    REQUIRE(e.file().filename() == "xbox.json");
    e.set_game("Own.exe", true);
    CHECK(e.file().filename() == "xbox.json");  // unpinned stays unpinned
    e.set_game("OwnDemo.exe", true);
    CHECK(e.file().filename() == "own.json");

    // A copy for another game does not claim the first one.
    e.set_game("Other.exe", true);
    r.tap("Profile");
    r.tap("Copy for Other");
    CHECK(e.profile().games == std::vector<std::string>{"Other.exe"});
}

TEST_CASE("an empty profile grows into a HOSAS") {
    Rig r;
    r.tap("Profile");
    r.tap("New, empty");
    CHECK(r.cockpit->instances().empty());
    for (int i = 0; i < 2; ++i) {
        r.pick("Joystick, on the desk");
        r.tap("Cockpit");
        r.tap("Add a control");
    }
    const Profile& p = r.editor->profile();
    REQUIRE(p.controls.size() == 2);
    CHECK(user_of(p, "vjoy:1:axis:X") == "stick.x");
    CHECK(user_of(p, "vjoy:2:axis:X") == "stick2.x");
}

TEST_CASE("a floor stick is put on the floor") {
    Rig r;
    r.tap("Profile");
    r.tap("New, empty");
    r.pick("Joystick, on the desk");
    const Pose desk = r.control("stick").pose;
    r.tap("Properties");
    r.tap("on the desk");
    CHECK(r.control("stick").pose == desk);
    r.tap("from the floor");
    const Placement& p = r.editor->profile().controls.at(0);
    CHECK(p.id == "stick");
    CHECK(p.pose.p.y < -0.8f);
    CHECK(user_of(r.editor->profile(), "vjoy:1:axis:X") == "stick.x");
}

TEST_CASE("the menu follows the control that was used last, without arranging too") {
    Rig r;
    const auto index = [&](const std::string& id) {
        for (size_t n = 0; n < r.cockpit->instances().size(); ++n)
            if (r.cockpit->instances()[n].id == id) return static_cast<int>(n);
        return -1;
    };
    const auto use = [&](const std::string& id) {
        const auto& i = r.cockpit->instances()[index(id)];
        r.hands[1].state.palm = translation(r.cockpit->world(i).apply(i.control->grip().center));
        r.step();
        r.hands[1].grip = 1;
        r.step();
        REQUIRE(r.cockpit->held_by(1) == index(id));
        r.hands[1] = idle();
        r.step(2);
    };
    REQUIRE(!r.cockpit->editing());
    use("stick");
    CHECK(r.cockpit->selected() == index("stick"));
    CHECK(r.shows("Properties"));
    r.tap("Properties");
    use("throttle");  // the page stays, for the other control
    CHECK(r.cockpit->selected() == index("throttle"));
    CHECK(!r.shows("Properties"));
    r.tap("← Back");
    r.tap("Rename");
    use("stick");  // the name is still that of the throttle
    CHECK(r.cockpit->selected() == index("throttle"));
    r.tap("Look");
    use("stick");
    CHECK(r.cockpit->selected() == index("stick"));
    CHECK(!r.shows("Properties"));  // still the look
    r.tap("Control");
    CHECK(r.shows("Properties"));
}

TEST_CASE("a new handlebar gets its axes") {
    Rig r;
    r.tap("Profile");
    r.tap("New, empty");
    r.pick("Handlebar, sport");
    const Profile& p = r.editor->profile();
    CHECK(p.controls.at(0).id == "handlebar");
    CHECK(p.controls[0].pose.p.y == Approx(-0.47f));
    CHECK(user_of(p, "vjoy:1:axis:X") == "handlebar.steer");
    CHECK(user_of(p, "vjoy:1:axis:Y") == "handlebar.gas");
    CHECK(user_of(p, "vjoy:1:axis:Z") == "handlebar.brake");
    CHECK(user_of(p, "vjoy:1:axis:RZ") == "handlebar.clutch");
}

TEST_CASE("HOSAS: both sticks at once") {
    const Profile p = parse_profile(read_json(kRoot / "tests/profiles/hosas.json"));
    Cockpit c(p, load_control_types(kRoot / "assets/controls"));
    std::array<HandFrame, 2> hands{idle(), idle()};
    const auto at = [&](int n) { return c.world(c.instances()[n]) * translation(c.instances()[n].control->grip().center); };
    for (int n = 0; n < 2; ++n) hands[n].state.palm = at(n);
    c.update(hands, kDt);
    hands[0].grip = hands[1].grip = 1;
    c.update(hands, kDt);
    REQUIRE(c.held_by(0) == 0);
    REQUIRE(c.held_by(1) == 1);
    hands[0].state.palm = hands[0].state.palm * rotation({0, 0, 1}, -30);
    hands[1].state.palm = hands[1].state.palm * rotation({0, 0, 1}, 30);
    hands[0].state.trigger = 1;
    c.update(hands, kDt);
    const OutputState out = route(c.bindings(p), c.channels());
    CHECK(out.at("vjoy").at("2:axis:X") == Approx(1));
    CHECK(out.at("vjoy").at("1:axis:X") == Approx(-1));
    CHECK(out.at("vjoy").at("2:button:1") == 1);
    CHECK(out.at("vjoy").at("1:button:1") == 0);
}

TEST_CASE("a new model needs only a folder") {
    Rig r;
    const auto folder = r.folder / "controls";
    std::filesystem::copy(kRoot / "assets/controls", folder, std::filesystem::copy_options::recursive);
    std::filesystem::copy(folder / "stick_basic", folder / "stick_mine", std::filesystem::copy_options::recursive);
    auto json = read_json(folder / "stick_mine/control.json");
    json["name"] = "My joystick";
    json["range_deg"] = 15;
    write_file(folder / "stick_mine/control.json", json.dump());
    Cockpit c(r.start, load_control_types(folder));
    Editor e(c, r.start, r.folder / "hotas.json", {}, r.folder / "user.memory");
    e.pin(translation({0, 2, -0.4f}));
    e.show(2);
    e.update({}, true, {}, kDt);
    CHECK(e.menu().has("My joystick"));
}

TEST_CASE("the colour of the hologram") {
    Rig r;
    const Vec3 orange = r.editor->profile().color;
    r.tap("Look");
    r.tap("Colour of the light");
    r.tap("Blue");
    CHECK(r.editor->profile().color.z == 1);
    CHECK(r.editor->unsaved());
    for (int i = 0; i < 36; ++i) r.tap("+");  // all the way round
    const Vec3 c = r.editor->profile().color;
    CHECK(c.z == Approx(1));
    CHECK(c.x == Approx(0.08f).epsilon(0.02));
    CHECK(c.y == Approx(0.55f).epsilon(0.1));
    r.tap("← Back");
    for (int i = 0; i < 37; ++i) r.tap("Undo");
    CHECK(length(r.editor->profile().color - orange) < 0.01f);

    auto j = read_json(kRoot / "tests/profiles/hotas.json");
    j["color"] = {0, 0, 0};
    CHECK_THROWS(parse_profile(j));  // would be invisible
}

TEST_CASE("transparency") {
    Rig r;
    r.tap("Look");
    r.tap("Controls: Hologram");
    CHECK(r.shows("14%"));
    r.tap("+");  // the first one on the page
    CHECK(r.editor->profile().opacity == Approx(0.8f));
    for (int i = 0; i < 12; ++i) r.tap("+");
    CHECK(r.editor->profile().opacity == 0);  // invisible
    CHECK(r.shows("100%"));
    for (int i = 0; i < 12; ++i) r.tap("-");
    CHECK(r.editor->profile().opacity == Approx(1));
    CHECK(r.editor->profile().reveal);
    r.tap("Show near a hand: yes");
    CHECK_FALSE(r.editor->profile().reveal);
    CHECK_FALSE(parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true)).reveal);
}

TEST_CASE("a panel with cells: fill, move, take off, resize, copy, remove") {
    Rig r;
    const auto placed = [&](const std::string& id) { return r.control(id).panel; };
    const auto grab = [&](Vec3 at) {
        r.hands[1] = idle();
        r.step();
        r.hands[1].state.palm = translation(at);
        r.step();
        r.hands[1].grip = 1;
        r.step();
    };
    const auto put = [&](Vec3 by) {
        r.hands[1].state.palm.p = r.hands[1].state.palm.p + by;
        r.step();
        r.hands[1].grip = 0;
        r.step(2);
        r.hands[1] = idle();
        r.step();
    };
    const auto world_of = [&](const std::string& id) {
        for (const auto& i : r.cockpit->instances())
            if (i.id == id) return r.cockpit->world(i);
        throw std::runtime_error("no " + id);
    };

    r.tap("Add a control");
    r.pick("Panel");
    CHECK_FALSE(r.shows("Bind its actions yourself"));
    r.tap("Add to the panel");
    CHECK(r.shows("Free cells: 8"));
    CHECK(r.shows("Panel"));  // joined to its edge
    r.pick("Button");
    r.pick("Toggle switch");
    CHECK(r.shows("Free cells: 6"));
    const std::string button = r.editor->profile().controls[r.start.controls.size() + 1].id, toggle = r.editor->profile().controls.back().id;
    CHECK(placed(button) == "grid");
    CHECK(r.control(toggle).slot.column == 1);
    CHECK(user_of(r.editor->profile(), "key:none").empty());
    // In line: one cell to the right on the panel.
    const Vec3 between = inverse(world_of(button)).apply(world_of(toggle).p);
    CHECK(between.x == Approx(Grid::kCellX));
    CHECK(std::fabs(between.y) + std::fabs(between.z) < 1e-4f);

    // By the handle everything moves, already while it is being held.
    const Vec3 was = world_of(button).p, panel_was = world_of("grid").p;
    grab(world_of("grid").apply(Grid{}.handle()));
    r.hands[1].state.palm.p = r.hands[1].state.palm.p + Vec3{0, 0.4f, 0};
    r.step();
    CHECK(world_of(button).p.y - was.y == Approx(0.4f).epsilon(0.01));
    put({});
    CHECK(length((world_of(button).p - was) - (world_of("grid").p - panel_was)) < 1e-4f);
    CHECK(placed(button) == "grid");

    // One hand cannot take the button off: it takes the panel.
    grab(world_of(button).apply({0, 0.012f, 0.004f}));
    CHECK(r.cockpit->instances()[r.cockpit->selected()].id == "grid");
    put({});
    // So the left one holds the panel all the time.
    r.hands[0].state.palm = translation(world_of("grid").apply(Grid{}.handle()));
    r.step();
    r.hands[0].grip = 1;
    r.step();
    // Two cells to the right it falls into place although the hand is a little off; far away it is on its own.
    grab(world_of(button).apply({0, 0.012f, 0.004f}));
    put(world_of("grid").rotate({2 * Grid::kCellX + 0.01f, 0.01f, 0}));
    CHECK(r.control(button).slot.column == 2);
    CHECK(length(inverse(world_of("grid")).apply(world_of(button).p) - Grid{}.place({2, 0}, {}).p) < 1e-4f);
    grab(world_of(button).apply({0, 0.012f, 0.004f}));
    put({0, 0.3f, 0});
    CHECK(placed(button).empty());
    grab(world_of(button).apply({0, 0.012f, 0.004f}));
    put({0, -0.3f, 0});
    CHECK(placed(button) == "grid");
    // Over the switch it goes to a free cell beside it.
    grab(world_of(button).apply({0, 0.012f, 0.004f}));
    put(world_of("grid").rotate({-Grid::kCellX, 0, 0}));
    CHECK(placed(button) == "grid");
    CHECK((r.control(button).slot.column != 1 || r.control(button).slot.row != 0));
    // It is still in the left hand, although the profile has changed so often.
    const float height = world_of("grid").p.y;
    r.hands[0].state.palm.p.y += 0.05f;
    r.step();
    CHECK(world_of("grid").p.y == Approx(height + 0.05f).epsilon(0.001));
    r.hands[0].grip = 0;
    r.step(2);
    CHECK(r.control("grid").pose.p.y == Approx(height + 0.05f).epsilon(0.001));
    r.hands[0] = idle();
    r.step();

    const Profile saved = parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true));
    CHECK(saved.controls.back().panel == "grid");
    CHECK(length(saved.controls.back().pose.p - r.editor->profile().controls.back().pose.p) < 3e-4f);

    // A copy brings its own buttons with bindings of their own.
    const auto select = [&](const std::string& id) {
        for (size_t n = 0; n < r.cockpit->instances().size(); ++n)
            if (r.cockpit->instances()[n].id == id) r.cockpit->select(static_cast<int>(n));
        r.editor->show(3);
        r.step();
    };
    select("grid");
    r.tap("Copy with its buttons");
    CHECK(r.editor->profile().controls.size() == r.start.controls.size() + 6);
    std::map<std::string, int> uses;
    for (const Binding& b : r.editor->profile().bindings) ++uses[b.target];
    for (const auto& [target, n] : uses) CHECK_MESSAGE(n == 1, target);
    CHECK(std::count_if(r.editor->profile().controls.begin(), r.editor->profile().controls.end(), [](const Placement& p) { return p.panel == "grid2"; }) == 2);

    // One cell: the first stays, there is no room for the other.
    select("grid");
    r.tap("Properties");
    for (int i = 0; i < 3; ++i) r.tap_pad(r.editor->menu().pad_of("-"));
    CHECK(grid_of(r.control("grid").params).columns == 1);
    CHECK(placed(button) == "grid");
    CHECK(placed(toggle) == "grid");  // in the second row
    CHECK(r.control(button).slot.row != r.control(toggle).slot.row);

    select(toggle);
    r.tap("Take off the panel");
    CHECK(placed(toggle).empty());
    select(button);
    r.tap("Whole panel");
    const Vec3 stays = world_of(button).p;
    r.tap("Delete");
    CHECK(placed(button).empty());
    CHECK(length(world_of(button).p - stays) < 1e-4f);
    CHECK_THROWS(grid_of({{"columns", 31}}));
}

TEST_CASE("a free panel in the menu: put on it, attach, join, turn, move, change the edge, take off, delete") {
    Rig r;
    const auto select = [&](const std::string& id) {
        for (size_t n = 0; n < r.cockpit->instances().size(); ++n)
            if (r.cockpit->instances()[n].id == id) r.cockpit->select(static_cast<int>(n));
        r.editor->show(3);
        r.step();
    };
    r.tap("Add a control");
    r.pick("Panel");
    const std::string table = r.editor->profile().controls.back().id;
    CHECK_FALSE(r.shows("Bind its actions yourself"));
    CHECK_FALSE(r.shows("Attach"));
    r.tap("Properties");
    CHECK(r.shows("Columns"));
    r.tap("anywhere");
    CHECK(r.shows("Width, cm"));
    CHECK_FALSE(r.shows("Columns"));
    select(table);
    r.tap("Attach");
    r.step(400);  // the message is gone
    r.tap("Put on it");
    r.pick("Joystick, on the desk");
    const std::string stick_id = r.editor->profile().controls.back().id;
    CHECK(r.control(stick_id).board == table);
    select(table);
    r.tap("Put on it");
    r.pick("Button");
    const std::string button = r.editor->profile().controls.back().id;
    CHECK(r.control(button).board == table);
    r.pick("Panel");
    const std::string wing = r.editor->profile().controls.back().id;
    CHECK(r.control(wing).mount.edge == Edge::Far);
    CHECK(r.control(wing).mount.angle == 45);

    select(wing);
    CHECK(r.shows("Angle"));
    r.tap("Edge: far");
    CHECK(r.control(wing).mount.edge == Edge::Right);
    CHECK(r.control(wing).mount.angle == 45);
    r.tap("Edge: right");
    r.tap("Edge: near");
    r.tap("Edge: left");
    CHECK(r.control(wing).mount.edge == Edge::None);
    r.tap("Properties");
    CHECK(r.shows("Turn"));
    select(button);
    const Mount was = r.control(button).mount;
    r.tap("Turn by 45°");
    CHECK(r.control(button).mount.turn == Approx(45));
    r.tap_pad(r.editor->menu().pad_of("+"));
    CHECK(r.control(button).mount.x == Approx(was.x + 0.01f));
    r.tap("What it is on");
    CHECK(r.cockpit->instances()[r.cockpit->selected()].id == table);

    // With cells again: the button goes into one, the stick stays where it is on its own.
    const Vec3 stick = r.control(stick_id).pose.p;
    r.tap("Properties");
    r.tap("cells");
    CHECK(r.control(button).panel == table);
    CHECK(r.control(stick_id).board.empty());
    CHECK(length(r.control(stick_id).pose.p - stick) < 1e-4f);
    r.tap("anywhere");
    CHECK(r.control(button).board == table);

    select(button);
    const Vec3 at = r.control(button).pose.p;
    r.tap("Take off");
    CHECK(r.control(button).board.empty());
    CHECK(length(r.control(button).pose.p - at) == Approx(0.08f));
    const Vec3 side = r.control(wing).pose.p;
    select(table);
    r.tap("Delete");
    CHECK(r.control(wing).board.empty());
    CHECK(length(r.control(wing).pose.p - side) < 1e-4f);
}

TEST_CASE("joined panels are undocked in the menu, from their own page and from that of the main one") {
    Rig r;
    r.editor->adjust([&](Profile& p) {
        p.controls = {{"desk", "grid_panel", translation({0, -0.3f, -0.5f}), nlohmann::json::object()}, {"left", "grid_panel", {}, {{"label", "SIDE"}}}, {"far", "grid_panel", {}, nlohmann::json::object()}, {"b", "button_round", {}, nlohmann::json::object()}};
        p.controls[1].board = p.controls[2].board = "desk";
        p.controls[1].mount = {Edge::Left, 0, 0, 0, 45}, p.controls[2].mount = {Edge::Far, 0, 0, 0, 90};
        p.controls[3].panel = "left", p.controls[3].slot = {0, 0};
        p.bindings.clear();
        arrange(p, r.cockpit->types());
    });
    r.cockpit->apply(r.editor->profile());
    r.editor->show(3);
    r.step();
    const auto& all = r.editor->profile().controls;
    r.cockpit->select(0);
    r.step(2);
    r.tap("Undock");
    CHECK(r.shows("What to undock"));
    const Vec3 was = r.cockpit->instances()[1].pose.p, button = r.cockpit->instances()[3].pose.p;
    r.tap("SIDE");
    CHECK(all[1].board.empty());
    CHECK(all[2].board == "desk");
    CHECK(length(all[1].pose.p - was) == Approx(0.1f));
    CHECK(length(all[3].pose.p - button) == Approx(0.1f));  // what is on it goes along
    r.tap("Undock");  // only one is left: at once
    CHECK(all[2].board.empty());
    CHECK_FALSE(r.shows("Undock"));
    r.tap("Undo");
    CHECK(all[2].board == "desk");
    r.cockpit->select(2);
    r.step(2);
    r.tap("Undock");
    CHECK(all[2].board.empty());
}

TEST_CASE("ten marks of a rotary switch have names, an order and buttons of their own") {
    CHECK(channel_name("dial.pos_10") == "Mark 10");
    CHECK(channel_name("dial.press_10") == "Press at mark 10");
    CHECK(channel_rank("dial.pos_2") < channel_rank("dial.pos_10"));
    CHECK(channel_rank("dial.pos_10") < channel_rank("dial.press_1"));

    const auto types = load_control_types(kRoot / "assets/controls");
    nlohmann::json params = types.at("selector_dial").params;
    params["positions"] = 10;
    params["initial"] = 10;
    const auto dial = make_control("rotary", params);
    Channels all, marks;
    dial->publish("dial", all);
    CHECK(all.at("dial.pos_10").value == 1);
    for (const auto& [name, c] : all)
        if (name.find(".pos_") != std::string::npos) marks[name] = c;
    REQUIRE(marks.size() == 10);
    Profile p;
    REQUIRE(bind_free(p, marks));
    for (int n = 1; n <= 10; ++n) CHECK(user_of(p, "vjoy:1:button:" + std::to_string(n)) == "dial.pos_" + std::to_string(n));
    params["positions"] = 11;
    CHECK_THROWS(make_control("rotary", params));
}

TEST_CASE("a rotary switch takes 2 x 2 cells of a panel") {
    Rig r;
    r.tap("Add a control");
    r.pick("Panel");  // 4 x 2
    r.tap("Add to the panel");
    r.pick("Button");
    r.pick("Rotary switch, 2×2");
    CHECK(r.shows("Free cells: 3"));
    const std::string button = r.editor->profile().controls[r.start.controls.size() + 1].id, dial = r.editor->profile().controls.back().id;
    CHECK(r.control(dial).panel == "grid");
    CHECK((r.control(dial).slot.column == 1 && r.control(dial).slot.row == 0));
    const Vec3 at = inverse(r.control("grid").pose).apply(r.control(dial).pose.p);
    CHECK(std::fabs(at.x) < 1e-4f);  // between the columns 1 and 2
    CHECK(std::fabs(at.z) < 0.005f);
    CHECK(r.editor->menu().pad_of("Rotary switch 2×2") < 0);  // three cells are free, but not 2 x 2
    for (int i = 0; i < 3; ++i) r.pick("Button");
    CHECK(r.shows("Free cells: 0"));

    const auto types = load_control_types(kRoot / "assets/controls");
    const auto file = nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true);
    const Profile again = parse_profile(file, types);
    for (const Placement& a : again.controls)
        if (a.panel == "grid")
            for (const Placement& b : again.controls)
                if (&a != &b && b.panel == "grid") CHECK_FALSE(overlap(a.slot, cells_of(a, types), b.slot, cells_of(b, types)));

    const nlohmann::json none = nlohmann::json::object();
    // A button that claims a cell under the dial has to go elsewhere, and a dial does not fit a single row.
    Profile p;
    p.controls = {{"g", "grid_panel", {}, {{"columns", 3}, {"rows", 2}}}, {"d", "selector_dial", {}, none, "g", {0, 0}}, {"b", "button_round", {}, none, "g", {1, 1}}};
    arrange(p, types);
    CHECK((p.controls[2].slot.column == 2 && p.controls[2].slot.row == 0));
    p.controls[0].params["rows"] = 1;
    arrange(p, types);
    CHECK(p.controls[1].panel.empty());
    CHECK(p.controls[2].panel == "g");
}

TEST_CASE("every control goes on a panel, stands on it and stays within its cells") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const nlohmann::json none = nlohmann::json::object();
    for (const auto& [id, type] : types) {
        if (joins(type)) continue;
        CAPTURE(id);
        Profile p;
        p.controls = {{"g", "grid_panel", translation({0.1f, -0.4f, -0.5f}), {{"columns", 12}, {"rows", 8}}}, {"b", "button_round", {}, none, "g", {0, 0}}, {"c", id, {}, none, "g"}};
        arrange(p, types);
        const Placement& c = p.controls[2];
        REQUIRE(c.panel == "g");
        CHECK(c.slot.column == 1);  // beside the button
        const Vec3 foot = inverse(p.controls[0].pose).apply(c.pose.apply(type.cells.mount));
        const Vec3 first = grid_of(p.controls[0].params).cell(c.slot);
        CHECK(std::fabs(foot.x - first.x - static_cast<float>(type.cells.columns - 1) / 2 * Grid::kCellX) < 1e-4f);
        CHECK(std::fabs(foot.z - first.z - static_cast<float>(type.cells.rows - 1) / 2 * Grid::kCellZ) < 1e-4f);
        CHECK(std::fabs(foot.y) < 1e-4f);
        Cockpit cockpit(p, types);  // and works there
        CHECK(cockpit.instances()[2].panel == 0);
    }
    // The name of a group stands in the gap of its bar.
    const auto drawn = [](const nlohmann::json& params) {
        Decoration d;
        make_control("grid", params)->decorate(d);
        return d;
    };
    CHECK(drawn({{"columns", 3}}).labels.empty());
    REQUIRE(drawn({{"columns", 3}, {"label", "RADIO"}}).labels.size() == 1);
    CHECK(drawn({{"columns", 3}, {"label", "RADIO"}}).blocks.size() == drawn({{"columns", 3}}).blocks.size() + 1);

    // One without "cells" gets them from its size.
    nlohmann::json own = {{"name", "Own"}, {"behavior", "button"}, {"bounds", {{"center", {0, 0, 0}}, {"radius", 0.1}}}};
    CHECK(parse_control_type("own", own, "").cells.columns == 3);
    own["cells"] = {0, 1};
    CHECK_THROWS(parse_control_type("own", own, ""));
}

TEST_CASE("the menu: tabs, undo and save are on every page, and buttons do not overlap") {
    Rig r;
    r.editor->offer(load_gloves(kRoot / "assets/gloves"), materials());
    for (int page = 0; page < 17; ++page) {
        CAPTURE(page);
        r.editor->show(page);
        r.step();
        for (const char* text : {"Cockpit", "Control", "Look", "Profile", "×"}) CHECK(r.editor->menu().pad_of(text) >= 0);
        CHECK(r.shows("Undo"));
        CHECK(r.shows("Saved"));
        const auto& pads = r.editor->menu().pads();
        for (size_t i = 0; i + 1 < pads.size(); ++i) {
            CAPTURE(i);
            CHECK(std::fabs(pads[i].center.x) + pads[i].half_x < Menu::kWidth / 2);
            CHECK(std::fabs(pads[i].center.z) + pads[i].half_z < Menu::kHeight / 2);
            for (size_t k = 0; k < i; ++k) {
                const Vec3 gap = pads[i].center - pads[k].center;
                CHECK((std::fabs(gap.x) > pads[i].half_x + pads[k].half_x || std::fabs(gap.z) > pads[i].half_z + pads[k].half_z));
            }
        }
    }
}

TEST_CASE("the menu: a long list of controls is scrolled") {
    Rig r;
    r.tap("Control");
    CHECK(r.shows("Choose a control"));
    r.tap("Joystick stick");
    CHECK(r.editor->menu().pad_of("Bindings") >= 0);
    const auto all = [&] { return "All controls: " + std::to_string(r.editor->profile().controls.size()); };
    r.tap("Cockpit");
    r.tap(all());
    CHECK(r.editor->menu().pad_of("scroll") < 0);  // they all fit
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Panel");
    const std::string panel = "Panel " + r.editor->profile().controls.back().id;
    r.tap("Add to the panel");
    r.pick("Rotary switch, 2×2");
    for (int i = 0; i < 4; ++i) r.pick("Button");
    r.tap("Cockpit");
    r.tap(all());
    CHECK(r.editor->menu().pad_of("Joystick stick") >= 0);
    CHECK(r.editor->menu().pad_of("BTN 6") < 0);

    r.hands[1].state.stick_y = -1;  // down
    r.step();
    CHECK(r.editor->menu().top() == 1);
    CHECK(r.cockpit->take_haptic(1).strength > 0);
    r.step(60);
    r.hands[1] = idle();
    r.step();
    const int bottom = r.editor->menu().top();
    CHECK(bottom == 1);  // 4 lines, the panel, 3 lines: 8 for 7 rows
    CHECK(r.editor->menu().pad_of("BTN 6") >= 0);
    CHECK(r.editor->menu().pad_of("Joystick stick") < 0);

    r.tap(panel);
    CHECK(r.editor->menu().pad_of("Copy with its buttons") >= 0);
    r.tap("← Back");
    CHECK(r.editor->menu().top() == bottom);  // where it was left

    // The bar, dragged by the finger.
    const Pad bar = r.editor->menu().pads()[r.editor->menu().pad_of("scroll")];
    const auto at = [&](float z, float height) { r.hands[1].fingertip = r.cockpit->menu_pose().apply(bar.center + Vec3{0, height, z}); r.step(); };
    at(bar.half_z * 0.9f, 0.02f);
    at(bar.half_z * 0.9f, -0.002f);
    for (int i = 10; i > -10; --i) at(bar.half_z * 0.09f * static_cast<float>(i), -0.002f);
    CHECK(r.editor->menu().top() == 0);
    at(-bar.half_z * 0.9f, 0.03f);
    CHECK(r.editor->menu().pad_of("Joystick stick") >= 0);
}

TEST_CASE("the style changes at once, is kept with the profile and can be undone") {
    Rig r;
    r.editor->offer({}, materials());
    CHECK(r.editor->profile().cover.style == Style::Hologram);
    r.tap("Look");
    r.tap("Controls: Hologram");
    CHECK(r.editor->profile().cover.style == Style::Hologram);  // until one is chosen
    r.tap("Olive");
    CHECK(r.editor->profile().cover.style == Style::Metal);
    CHECK(r.editor->profile().cover.material == "olive");
    CHECK(parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true)).cover.material == "olive");
    r.tap("Undo");
    CHECK(r.editor->profile().cover.style == Style::Hologram);

    auto j = read_json(kRoot / "tests/profiles/hotas.json");
    j["style"] = "wood";
    CHECK_THROWS(parse_profile(j));
}

TEST_CASE("a control has a look and a transparency of its own, the others follow the profile") {
    Rig r;
    r.editor->offer({}, materials());
    const Profile& p = r.editor->profile();
    const auto look = [&](const std::string& id) { return look_of(r.control(id), p); };
    const auto again = [&] { return parse_profile(nlohmann::json::parse(to_text(p), nullptr, true, true), r.cockpit->types()); };
    r.tap("Control");
    r.tap("Joystick stick");
    r.tap("Look and size: as all");
    CHECK_FALSE(r.shows("Main colour"));
    r.tap("Carbon");
    CHECK(look("stick").cover.style == Style::Metal);
    CHECK(look("stick").cover.material == "carbon");
    CHECK(look("throttle").cover == p.cover);
    CHECK(p.cover.style == Style::Hologram);
    r.tap("Main colour");
    r.tap("Red");
    CHECK(r.control("stick").cover->paint.main);
    CHECK_FALSE(p.cover.paint.main);
    r.tap("← Back");  // to the look of this control, not to the general one
    CHECK(r.shows("As all"));
    const size_t n = static_cast<size_t>(&r.control("stick") - p.controls.data());
    Profile read = again();
    CHECK(look_of(read.controls[n], read).cover.material == "carbon");
    CHECK(read.controls[n].cover->paint.main->x == Approx(0.45f));

    // Transparency on its own.
    r.editor->adjust([n](Profile& q) { q.controls[n].opacity = 0.3f; });
    CHECK(look("stick").opacity == Approx(0.3f));
    CHECK(look("throttle").opacity == p.opacity);
    read = again();
    CHECK(*read.controls[n].opacity == Approx(0.3f));
    r.tap("← Back");
    CHECK(r.shows("Look and size: Carbon, 70%"));
    r.tap("Look and size: Carbon, 70%");
    r.tap("As all");
    CHECK_FALSE(r.control("stick").cover);
    CHECK(r.control("stick").opacity);
    r.tap("Undo");
    CHECK(r.control("stick").cover);
    r.tap("Main colour");
    r.tap("Undo");  // the paint
    r.tap("Undo");
}

TEST_CASE("the page with the colours of a control closes when its look is undone") {
    Rig r;
    r.editor->offer({}, materials());
    r.tap("Control");
    r.tap("Joystick stick");
    r.tap("Look and size: as all");
    r.tap("Olive");
    r.tap("Colour of the handles");
    r.tap("Undo");
    CHECK_FALSE(r.control("stick").cover);
    CHECK(r.shows("As all"));
}

TEST_CASE("looks: a control on a panel follows it, the file says no more than it has to") {
    auto j = read_json(kRoot / "tests/profiles/hotas.json");
    CHECK(to_text(parse_profile(j)).find("material_colors") == std::string::npos);
    Profile p = parse_profile(j);
    p.cover.use_material("olive");
    p.cover.paint.main = Vec3{0.5f, 0, 0};
    p.controls[0].cover = p.cover;
    p.controls[0].cover->paint = {};  // the same material without the paint
    p.controls[1].panel = p.controls[0].id;
    p.controls[0].opacity = 0.5f;
    CHECK(look_of(p.controls[1], p).cover == *p.controls[0].cover);
    CHECK(look_of(p.controls[1], p).opacity == 0.5f);
    p.controls[1].cover = Cover{};
    p.controls[1].opacity = 1.0f;
    CHECK(look_of(p.controls[1], p).cover == Cover{});
    CHECK(look_of(p.controls[1], p).opacity == 1);
    p.controls[1].panel.clear();
    const Profile again = parse_profile(nlohmann::json::parse(to_text(p), nullptr, true, true));
    CHECK(*again.controls[0].cover == *p.controls[0].cover);
    CHECK(again.controls[1].cover->style == Style::Hologram);

    j["controls"][0]["material"] = "carbon";  // enough by itself
    CHECK(parse_profile(j).controls[0].cover->style == Style::Metal);
    j["controls"][0]["opacity"] = 2;
    CHECK_THROWS(parse_profile(j));
    j["controls"][0]["opacity"] = 1;
    j["controls"][0]["style"] = "wood";
    CHECK_THROWS(parse_profile(j));
}

TEST_CASE("gloves are chosen in the menu and kept with the profile") {
    Rig r;
    r.editor->offer(load_gloves(kRoot / "assets/gloves"), materials());
    CHECK(r.editor->profile().gloves == kDefaultGlove);
    r.tap("Look");
    r.tap("Gloves: Neutral");
    CHECK(r.editor->menu().pad_of("Neutral") >= 0);
    r.tap("Pilot");
    CHECK(r.editor->profile().gloves == "flight");
    CHECK(parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true)).gloves == "flight");
    r.tap("Like the controls");
    CHECK(r.editor->profile().gloves == "plain");
    CHECK_FALSE(r.shows("Main colour"));
    r.tap("← Back");
    CHECK(r.editor->profile().watch == Wrist::None);
    r.tap("On the left");
    CHECK(r.editor->profile().watch == Wrist::Left);
    CHECK(parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true)).watch == Wrist::Left);
    CHECK_THROWS(parse_wrist("nose"));
}

TEST_CASE("own colours for controls and gloves") {
    Rig r;
    r.editor->offer(load_gloves(kRoot / "assets/gloves"), materials());
    r.tap("Look");
    r.tap("Controls: Hologram");
    CHECK_FALSE(r.shows("Main colour"));  // a hologram only has its light
    r.tap("Wood and brass");
    r.tap("+");  // the first one: the backlight
    CHECK(r.editor->profile().backlight == Approx(0.1f));
    CHECK(parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true)).backlight == Approx(0.1f));
    r.tap("Colour of the handles");
    CHECK(r.shows("17°"));  // of the wood
    r.tap("Deep blue");
    const Profile& p = r.editor->profile();
    REQUIRE(p.cover.paint.second);
    CHECK_FALSE(p.cover.paint.main);
    CHECK(p.cover.paint.second->z == Approx(0.42f));
    r.tap("← Back");
    r.tap("Main colour");
    r.tap("Red");
    r.tap("Original colour");
    CHECK_FALSE(p.cover.paint.main);
    r.tap("Red");

    const Profile again = parse_profile(nlohmann::json::parse(to_text(p), nullptr, true, true));
    CHECK(length(*again.cover.paint.main - *p.cover.paint.main) < 0.001f);
    CHECK(length(*again.cover.paint.second - *p.cover.paint.second) < 0.001f);
    CHECK(again.glove_paint == Paint{});

    r.tap("← Back");
    r.tap("Olive");  // another material comes in its own colours
    CHECK(p.cover.paint == Paint{});
    r.tap("Undo");
    CHECK(p.cover.paint.main);
    r.tap("Hologram");
    r.tap("Wood and brass");  // the same one keeps them
    CHECK(p.cover.paint.main);

    r.tap("← Back");
    r.tap("Gloves: Neutral");
    r.tap("Second colour");
    r.tap("Yellow");
    CHECK(p.glove_paint.second);
    r.tap("← Back");
    r.tap("Spacesuit");
    CHECK(p.glove_paint == Paint{});

    auto j = read_json(kRoot / "tests/profiles/hotas.json");
    j["glove_colors"] = {{"main", {0, 0, 2}}};
    CHECK_THROWS(parse_profile(j));
}

TEST_CASE("paint reaches the right parts") {
    const Material steel = materials().front();
    const Material m = painted(steel, {Vec3{0.6f, 0.6f, 0.6f}, Vec3{0.4f, 0, 0}});
    const Vec3 dark{0.055f, 0.06f, 0.07f};
    CHECK(coat_of(m, "base", dark).color == Vec3{0.6f, 0.6f, 0.6f});
    CHECK(coat_of(m, "handle", dark).color == Vec3{0.4f, 0, 0});
    CHECK(coat_of(m, "handle", dark).surface == Surface::Metal);
    CHECK(m.light());  // gets dark letters
    CHECK_FALSE(steel.light());
    for (const Glove& g : load_gloves(kRoot / "assets/gloves")) {
        if (g.zones.empty()) continue;
        CAPTURE(g.id);
        const Glove now = painted(g, {Vec3{0, 0, 1}, Vec3{1, 0, 0}});
        CHECK(color_of(now, false) == Vec3{0, 0, 1});
        CHECK(color_of(now, true) == Vec3{1, 0, 0});
        CHECK(painted(g, {}).zones.at("back").color == g.zones.at("back").color);
    }
}

TEST_CASE("materials: files are read, those with mistakes are left out and named") {
    const auto all = materials();
    CHECK(all.size() >= 8);
    CHECK(all.front().id == kDefaultMaterial);
    CHECK_THROWS_WITH(parse_material("x", R"({"name": "X", "parts": {"nose": {}}})"), "material 'x': there is no part \"nose\"");
    CHECK_THROWS(parse_material("x", R"({"name": "X", "parts": {"body": {"color": [0, 0, 0], "finish": "jelly"}}})"));
    CHECK_THROWS(parse_material("x", R"({"name": "X", "parts": {"body": {"color": [0, 0, 7]}}})"));

    const auto folder = std::filesystem::temp_directory_path() / "anycockpit_test_materials";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    write_file(folder / "broken.json", "{");
    std::vector<std::string> problems;
    CHECK(load_materials(folder, problems).size() == 1);  // steel is always there
    CHECK(problems.size() == 1);
    CHECK(load_materials(folder / "none", problems).size() == 1);
    std::filesystem::remove_all(folder);
}

TEST_CASE("materials: which part gets which coat") {
    const Material m = parse_material("x", R"({"name": "X", "parts": {"body": {"color": [0.5, 0.5, 0.5], "finish": "paint"},
        "grip": {"color": [0.2, 0.1, 0], "finish": "wood"}, "trim": {"color": [0.9, 0.6, 0.2]}}})");
    const Vec3 dark{0.055f, 0.06f, 0.07f};
    CHECK(coat_of(m, "base", dark).surface == Surface::Paint);
    CHECK(coat_of(m, "handle", dark).surface == Surface::Wood);
    CHECK(coat_of(m, "wheel", {0.8f, 0.8f, 0.8f}).surface == Surface::Metal);
    CHECK(coat_of(m, "handle", {0.33f, 0.35f, 0.38f}) == Coat{{0.33f, 0.35f, 0.38f}});       // left out
    CHECK(coat_of(m, "trigger_left", {0.62f, 0.04f, 0.02f}) == Coat{{0.62f, 0.04f, 0.02f}});  // a colour of its own
    CHECK(coat_of(m, "block", {0.1f, 0.1f, 0.1f}).color.x > coat_of(m, "block", {0.05f, 0.05f, 0.05f}).color.x);
    CHECK(m.light());
    CHECK_FALSE(Material{}.light());
}

TEST_CASE("gloves: files are read, mistakes in them are named") {
    const auto all = load_gloves(kRoot / "assets/gloves");
    CHECK(all.size() >= 5);
    CHECK(all.front().id == kDefaultGlove);
    CHECK(all.back().zones.empty());
    CHECK_THROWS_WITH(parse_glove("x", R"({"name": "X", "zones": {"nose": {}}})"), "glove 'x': there is no zone \"nose\"");
    CHECK_THROWS(parse_glove("x", R"({"name": "X", "zones": {}})"));
    CHECK_THROWS(parse_glove("x", R"({"name": "X", "zones": {"back": {"color": [0, 0, 0], "finish": "wood"}}})"));
    CHECK_THROWS(parse_glove("x", R"({"name": "X", "zones": {"back": {"color": [0, 0, 0], "raise_mm": 9}}})"));
}

TEST_CASE("the templates fill an empty folder of profiles and then stay out of it") {
    const auto root = std::filesystem::temp_directory_path() / "anycockpit_test_root";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "templates");
    write_file(root / "templates/a.json", "1");
    write_file(root / "templates/b.json", "1");
    write_file(root / "templates/note.md", "1");
    const auto folder = player_profiles(root);
    CHECK(std::filesystem::exists(folder / "a.json"));
    CHECK(std::filesystem::exists(folder / "b.json"));
    CHECK_FALSE(std::filesystem::exists(folder / "note.md"));

    write_file(folder / "a.json", "2");  // the player's version
    std::filesystem::remove(folder / "b.json");
    player_profiles(root);
    CHECK(read_json(folder / "a.json") == 2);
    CHECK_FALSE(std::filesystem::exists(folder / "b.json"));
    std::filesystem::remove_all(root);
}

TEST_CASE("a broken control is left out, the others work") {
    const auto folder = std::filesystem::temp_directory_path() / "anycockpit_test_controls";
    std::filesystem::remove_all(folder);
    const auto put = [&](const std::string& name, const std::string& text, bool model = true) {
        std::filesystem::create_directories(folder / name);
        std::ofstream(folder / name / "control.json") << text;
        if (model) std::ofstream(folder / name / "model.glb") << "x";
    };
    const auto button = read_json(kRoot / "assets/controls/button_round/control.json");
    auto strange = button;
    strange["behavior"] = "catapult";
    put("good", button.dump());
    put("cut_off", "{ \"name\": ");
    put("no_model", button.dump(), false);
    put("strange", strange.dump());
    std::vector<std::string> problems;
    const auto types = usable_control_types(folder, problems);
    CHECK(types.size() == 1);
    CHECK(types.count("good") == 1);
    CHECK(problems.size() == 3);
    CHECK_THROWS(load_control_types(folder));
    std::filesystem::remove_all(folder);
}

TEST_CASE("templates of a new version reach the player once") {
    const auto root = std::filesystem::temp_directory_path() / "anycockpit_test_templates";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "templates");
    std::filesystem::create_directories(root / "profiles");
    const auto put = [&](const char* file, const char* text) { std::ofstream(root / file) << text; };
    put("templates/hotas.json", "{}");
    put("templates/car.json", "{}");
    put("profiles/hotas.json", R"({"mine": 1})");
    Memory memory;
    CHECK(add_new_templates(root, memory) == std::vector<std::string>{"car"});
    CHECK(read_json(root / "profiles/hotas.json").contains("mine"));  // not touched

    std::filesystem::remove(root / "profiles/car.json");
    memory.save(root / "user.json");
    memory = Memory::load(root / "user.json");
    CHECK(add_new_templates(root, memory).empty());  // deleted on purpose

    put("templates/helicopter.json", "{}");
    CHECK(add_new_templates(root, memory) == std::vector<std::string>{"helicopter"});
    std::filesystem::remove_all(root);
}

TEST_CASE("an MFD has both keys to bind and a window to choose, which can be taken away again") {
    Rig r;
    r.editor->offer_windows([] { return std::vector<WindowName>{"Discord.exe"}; });
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("MFD display");
    const std::string id = r.editor->profile().controls.back().id;
    CHECK(r.shows("Bindings"));
    r.tap("Window: choose");
    r.tap("Discord");
    CHECK(r.control(id).params.at("window") == "Discord.exe");
    r.tap("No window");
    CHECK(r.control(id).params.at("window") == "");
    r.tap("← Back");
    r.tap("Rename");
    r.tap("→");
    r.tap("N");
    CHECK(r.control(id).params.at("marks").at(0) == "N");
}

TEST_CASE("a window of the desktop is added, chosen and kept") {
    Rig r;
    r.editor->offer_windows([] { return std::vector<WindowName>{"screen:1", "Discord.exe", "notepad.exe"}; });
    const size_t bindings = r.editor->profile().bindings.size();
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Desktop window");
    CHECK(r.editor->profile().bindings.size() == bindings);  // it sends nothing
    const std::string id = r.editor->profile().controls.back().id;
    r.tap("Window: choose");
    CHECK(r.shows("Screen 1"));
    r.tap("Discord");
    CHECK(r.control(id).params.at("window") == "Discord.exe");
    r.tap("← Back");
    CHECK(r.shows("Window: Discord"));
    const auto& control = *r.cockpit->instances().back().control;
    REQUIRE(control.screen());
    CHECK(control.screen()->source == "Discord.exe");
    CHECK(control.screen()->half_x == Approx(0.25f));
    // It takes the shape of what it shows; the longer side stays.
    const int n = static_cast<int>(r.cockpit->instances().size()) - 1;
    r.cockpit->fit(n, 2);
    CHECK(control.screen()->half_z == Approx(0.125f));
    const float wide = r.cockpit->instances().back().type.radius;
    r.cockpit->fit(n, 0.5f);
    CHECK(control.screen()->half_x == Approx(0.125f));
    CHECK(control.screen()->half_z == Approx(0.25f));
    CHECK(r.cockpit->instances().back().type.radius > wide);
    const auto fixed = make_control("window", {{"shape", "4:3"}});
    fixed->fit(2);
    CHECK(fixed->screen()->half_x / fixed->screen()->half_z == Approx(4.0f / 3));
    CHECK(control.pads().empty());  // the ray and the finger go through it

    CHECK_THROWS(make_control("window", {{"width", 9}}));
    CHECK_THROWS(make_control("window", {{"shape", "round"}}));
    CHECK_THROWS(make_control("window", {{"fps", 0}}));
}

TEST_CASE("each position of a mode lever has its own settings and names in the menu") {
    Rig r;
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Mode lever, upright grip");
    const std::string id = r.editor->profile().controls.back().id;
    std::string bound;
    for (const Binding& b : r.editor->profile().bindings)
        if (b.channel.rfind(id + ".", 0) == 0) bound += " " + b.channel.substr(id.size() + 1);
    CHECK(bound.find(" thrust") != std::string::npos);
    CHECK(bound.find(" pos_5") != std::string::npos);
    CHECK(bound.find(" pos_6") == std::string::npos);
    CHECK(bound.find(" enter_") == std::string::npos);  // or every position would take three buttons
    CHECK(bound.find(" trigger") == std::string::npos);

    r.tap("Properties");
    CHECK(r.shows("hand on top"));
    r.tap("Each position: place, trigger, lever");
    r.tap("back");
    CHECK(r.control(id).params.at("trigger")[0] == "back");
    CHECK(r.control(id).params.at("trigger")[1] == "forward");
    r.tap("2");
    r.tap("stiff");
    CHECK(r.control(id).params.at("lever")[1] == "stiff");
    CHECK(r.control(id).params.at("lever")[0] == "stays");
    CHECK(r.shows("25"));
    for (int i = 0; i < 9 && r.editor->menu().pad_of("+") >= 0; ++i) r.tap("+");  // stops before the next one
    CHECK(r.control(id).params.at("places") == nlohmann::json{0.0, 40.0, 50.0, 75.0, 100.0});
    r.tap("-");
    CHECK(r.control(id).params.at("places")[1] == 35.0);
}
