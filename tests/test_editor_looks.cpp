#include "rig.h"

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

TEST_CASE("a hand on a control: its own transparency, then that of the profile, and none on an invisible control") {
    Rig r;
    r.editor->offer({}, materials());
    const auto hand = [&](const std::string& id) { return look_of(r.control(id), r.editor->profile()).hand; };
    CHECK_FALSE(hand("stick"));
    const size_t n = static_cast<size_t>(&r.control("stick") - r.editor->profile().controls.data());
    r.editor->adjust([n](Profile& p) { p.controls[n].opacity = 0.0f; });
    CHECK(hand("stick") == 0.0f);
    CHECK_FALSE(hand("throttle"));
    r.editor->adjust([](Profile& p) { p.glove_opacity_held = 0.5f; });
    CHECK(hand("stick") == 0.5f);
    CHECK(hand("throttle") == 0.5f);
    r.editor->adjust([n](Profile& p) { p.controls[n].hand = 1.0f; });
    CHECK(hand("stick") == 1.0f);
    const Profile again = parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true), r.cockpit->types());
    CHECK(again.controls[n].hand == 1.0f);
    auto j = nlohmann::json::parse(to_text(again), nullptr, true, true);
    j["controls"][n]["hand_opacity"] = 2;
    CHECK_THROWS(parse_profile(j, r.cockpit->types()));

    r.tap("Control");
    r.tap("Joystick stick");
    r.tap("Look and size: as all, 100%");
    CHECK(r.shows("Hand on it"));
    CHECK(r.shows("0%"));
    r.editor->adjust([n](Profile& p) { p.controls[n].hand.reset(), p.glove_opacity_held.reset(), p.controls[n].opacity.reset(); });
    r.step();
    CHECK(r.shows("auto"));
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
    r.scroll_down();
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
    r.scroll_down();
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
