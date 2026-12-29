#include "rig.h"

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
    r.tap("Open the panel");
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
