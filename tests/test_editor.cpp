#include "rig.h"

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
    r.tap("Size");
    CHECK(r.shows("100%"));
    CHECK_FALSE(r.shows("Length of the travel"));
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

TEST_CASE("the title says what the pointed part of a page is for") {
    Rig r;
    r.tap("Control");
    r.tap("Throttle throttle");
    r.tap("Sensitivity");
    const std::string hint = "Jumps over the dead zone that the game itself has";
    CHECK_FALSE(r.shows(hint));
    const Pose menu = r.cockpit->menu_pose();
    const auto& pads = r.editor->menu().pads();
    Vec3 lowest{0, 0, -1};
    for (size_t k = 0; k < pads.size(); ++k)
        if (!pads[k].inert && r.editor->menu().hint_at(pads[k].center) == hint) lowest = pads[k].center;
    REQUIRE(lowest.z > -1);
    r.hands[1].fingertip = menu.apply(lowest + Vec3{0, 0.01f, 0});
    r.step(2);
    CHECK(r.shows(hint));
    r.hands[1] = idle();
    r.step(2);
    CHECK_FALSE(r.shows(hint));
}

TEST_CASE("a throttle can be longer and its base flat") {
    Rig r;
    r.tap("Control");
    r.tap("Throttle throttle");
    r.tap("Size");
    CHECK(r.shows("Length of the travel"));
    CHECK(r.shows("Height of the base"));
    r.editor->adjust([](Profile& p) {
        for (Placement& c : p.controls)
            if (c.id == "throttle") c.params["base_height"] = 0.1, c.params["base_length"] = 1.5;
    });
    r.step();
    CHECK(r.shows("10%"));
    CHECK(r.shows("150%"));
    r.editor->adjust([](Profile& p) {
        for (Placement& c : p.controls)
            if (c.id == "throttle") c.params["base_height"] = 0;
    });
    r.step();
    CHECK(r.control("throttle").params["base_height"] != 1);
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
