#include "rig.h"

TEST_CASE("a control put in place of a deleted one takes over its bindings") {
    const auto of = [](const Rig& r, const std::string& id) {
        std::map<std::string, std::string> all;
        for (const Binding& b : r.editor->profile().bindings)
            if (b.channel.starts_with(id + ".")) all[b.channel.substr(id.size())] = b.target;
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
    r.tap("Joystick");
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
    r.tap("Works: always");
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

TEST_CASE("the mode of the throttle") {
    Rig r("xbox");
    r.tap("Control");
    r.tap("Throttle");
    r.tap("Properties");
    CHECK_FALSE(r.shows("Detent at, %"));
    r.tap("one-sided");
    CHECK(r.shows("Detent at, %"));
    CHECK(r.cockpit->channels().at("throttle.value").value == 0);  // not the middle, where the profile had put it
    r.tap("two-sided");
    CHECK(r.cockpit->channels().at("throttle.value").value == 0.5f);
}

TEST_CASE("a new handlebar gets its axes") {
    Rig r;
    r.tap("Profile");
    r.tap("New profile");
    r.tap("Empty");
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

TEST_CASE("each position of a mode lever has its own settings and names in the menu") {
    Rig r;
    r.tap("Cockpit");
    r.tap("Add a control");
    r.pick("Mode lever, upright grip");
    const std::string id = r.editor->profile().controls.back().id;
    std::string bound;
    for (const Binding& b : r.editor->profile().bindings)
        if (b.channel.starts_with(id + ".")) bound += " " + b.channel.substr(id.size() + 1);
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
