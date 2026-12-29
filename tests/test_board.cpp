#include <doctest.h>

#include "core/board.h"
#include "core/grid.h"
#include "editor/changes.h"
#include "editor/check.h"
#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
constexpr float kDt = 1 / 72.0f;

const std::map<std::string, ControlType>& types() {
    static const auto all = load_control_types(kRoot / "assets/controls");
    return all;
}

json file(std::vector<json> controls) {
    for (json& c : controls)
        if (!c.contains("position")) c["position"] = {0, 0, 0};
    return {{"version", 1}, {"name", "T"}, {"controls", controls}, {"bindings", json::array()}};
}

const json kTable{{"id", "table"}, {"type", "grid_panel"}, {"position", {0, -0.5, -0.4}}, {"params", {{"layout", "free"}, {"width_cm", 80}, {"depth_cm", 40}}}};
const json kWing{{"id", "wing"}, {"type", "grid_panel"}, {"panel", "table"}, {"edge", "right"}, {"angle", 90}, {"params", {{"layout", "free"}, {"width_cm", 30}, {"depth_cm", 20}}}};

const Placement& find(const Profile& p, const std::string& id) {
    for (const Placement& c : p.controls)
        if (c.id == id) return c;
    throw std::runtime_error("no " + id);
}
bool near(Vec3 a, Vec3 b, float by = 1e-4f) { return length(a - b) < by; }

}  // namespace

TEST_CASE("boards: what stands on a free panel, on another one at its edge and in the cells of one that lies there") {
    // In the wrong order in the file.
    const Profile p = parse_profile(file({{{"id", "button"}, {"type", "button_round"}, {"panel", "grid"}, {"slot", {0, 0}}},
                                          {{"id", "grid"}, {"type", "grid_panel"}, {"panel", "wing"}, {"place", {0, 0, 0}}, {"params", {{"columns", 1}, {"rows", 1}}}}, kWing,
                                          {{"id", "stick"}, {"type", "stick_basic"}, {"panel", "table"}, {"place", {0.3, 0.05, 90}}}, kTable}), types());
    const Vec3 mount = types().at("stick_basic").cells.mount;
    CHECK(near(find(p, "stick").pose.apply(mount), {0.3f, -0.5f, -0.35f}));
    CHECK(near(find(p, "stick").pose.rotate({0, 0, -1}), {-1, 0, 0}));
    // Upright at the right edge, facing the table.
    CHECK(near(find(p, "wing").pose.p, {0.4f, -0.4f, -0.4f}));
    CHECK(near(find(p, "grid").pose.p, {0.4f, -0.4f, -0.4f}));
    CHECK(near(find(p, "grid").pose.rotate({0, 1, 0}), {-1, 0, 0}));
    CHECK(near(find(p, "button").pose.rotate({0, 1, 0}), {-1, 0, 0}));
    CHECK(length(find(p, "button").pose.p - find(p, "grid").pose.p) < 0.03f);

    // The file says the same again; a moved table takes everything along.
    json again = json::parse(to_text(p), nullptr, true, true);
    CHECK(to_text(parse_profile(again, types())) == to_text(p));
    for (json& c : again["controls"])
        if (c["id"] == "table") c["position"] = {0, -0.3, -0.4};
    CHECK(near(find(parse_profile(again, types()), "button").pose.p, find(p, "button").pose.p + Vec3{0, 0.2f, 0}));
    CHECK(near(find(parse_profile(again), "stick").pose.p, find(p, "stick").pose.p, 3e-4f));  // without the types it stays as written
}

TEST_CASE("boards: wrong places") {
    // In a ring, on something that is no panel, with an edge for a stick, on nothing.
    const auto on = [](const char* id, const char* type, const char* panel, const char* edge) {
        json c{{"id", id}, {"type", type}, {"panel", panel}};
        if (*edge) c["edge"] = edge;
        else c["place"] = {0, 0, 0};
        return c;
    };
    const Profile p = parse_profile(file({on("a", "grid_panel", "b", "far"), on("b", "grid_panel", "a", "far"), on("self", "grid_panel", "self", "far"), kTable,
                                          on("stick", "stick_basic", "table", "left"), on("lost", "button_round", "nowhere", ""), on("odd", "button_round", "stick", "")}), types());
    CHECK(find(p, "a").board.empty() != find(p, "b").board.empty());
    for (const char* id : {"self", "stick", "lost", "odd"}) CHECK_MESSAGE(find(p, id).board.empty(), id);
    CHECK_THROWS(parse_profile(file({kTable, on("w", "grid_panel", "table", "top")}), types()));

    // Not beyond the edges, and the check says so.
    const json far_out = file({kTable, {{"id", "stick"}, {"type", "stick_basic"}, {"panel", "table"}, {"place", {2, 0, 0}}}});
    CHECK(find(parse_profile(far_out, types()), "stick").mount.x == Approx(0.4f));
    const auto says = [](const json& profile, const char* what) {
        const auto found = check_profile(profile, types());
        return std::any_of(found.begin(), found.end(), [&](const Finding& f) { return f.kind == Finding::Kind::Warning && f.text.find(what) != std::string::npos; });
    };
    CHECK(says(far_out, "outside of \"table\""));
    CHECK(says(file({kTable, on("stick", "stick_basic", "table", "left")}), "cannot stand so"));
    CHECK(says(file({kTable, {{"id", "b"}, {"type", "button_round"}, {"panel", "table"}, {"slot", {0, 0}}}}), "has no cells"));

    for (const json& params : {json{{"width_cm", 200}}, json{{"depth_cm", 1}}, json{{"layout", "round"}}, json{{"columns", 31}}}) CHECK_THROWS(make_control("grid", params));
}

TEST_CASE("boards: a panel changes between cells and free places") {
    const json cells{{"id", "grid"}, {"type", "grid_panel"}, {"position", {0, -0.3, -0.5}}, {"params", {{"columns", 4}, {"rows", 2}}}};
    Profile p = parse_profile(file({cells, {{"id", "a"}, {"type", "button_round"}, {"panel", "grid"}, {"slot", {3, 1}}}, {{"id", "b"}, {"type", "toggle"}, {"panel", "grid"}, {"slot", {0, 0}}}}), types());
    const Vec3 a = find(p, "a").pose.p, b = find(p, "b").pose.p;
    p.controls[0].params["layout"] = "free";
    arrange(p, types());
    CHECK(find(p, "a").panel.empty());
    CHECK(find(p, "a").board == "grid");
    CHECK(near(find(p, "a").pose.p, a, 0.001f));
    CHECK(near(find(p, "b").pose.p, b, 0.001f));
    p.controls[0].params["layout"] = "cells";
    arrange(p, types());
    CHECK(find(p, "a").panel == "grid");
    CHECK((find(p, "a").slot.column == 3 && find(p, "a").slot.row == 1));
    CHECK((find(p, "b").slot.column == 0 && find(p, "b").slot.row == 0));
}

TEST_CASE("boards: how something is turned survives being laid on the surface") {
    const Board b{0.2f, 0.15f, true};
    for (const float turn : {0.0f, 60.0f, -150.0f}) {
        const Mount m{Edge::None, 0.1f, -0.05f, turn};
        const Vec3 foot{0.01f, -0.02f, 0};
        const auto back = place_on(b, mounted(b, m, foot), foot, 0.01f);
        REQUIRE(back);
        CHECK(back->mount.x == Approx(m.x));
        CHECK(back->mount.z == Approx(m.z));
        CHECK(std::fabs(std::remainder(back->mount.turn - turn, 360.0f)) < 0.1f);
    }
    const Board panel{0.1f, 0.06f, false};
    const Vec3 hinge{0, 0, panel.half_z};
    for (const float angle : {-90.0f, -47.0f, 0.0f, 33.0f, 90.0f}) {
        CAPTURE(angle);
        for (const Edge edge : {Edge::Far, Edge::Left, Edge::Right, Edge::Near}) {
            const auto joined = join_to(b, panel, mounted(b, {edge, 0.04f, 0, 0, angle}, hinge), 0.01f);
            REQUIRE(joined);
            CHECK(joined->mount.edge == edge);
            CHECK(joined->mount.x == Approx(0.04f));
            CHECK(std::fabs(joined->mount.angle - angle) < 0.1f);
        }
        if (angle <= 0) continue;
        for (const float turn : {0.0f, 90.0f}) {  // in the middle of it
            const auto stands = join_to(b, panel, mounted(b, {Edge::None, 0.02f, 0.01f, turn, angle}, hinge), 0.01f);
            REQUIRE(stands);
            CHECK(stands->mount.edge == Edge::None);
            CHECK(stands->mount.x == Approx(0.02f));
            CHECK(std::fabs(stands->mount.angle - angle) < 0.1f);
            CHECK(std::fabs(std::remainder(stands->mount.turn - turn, 360.0f)) < 0.1f);
        }
    }
    // Whatever edge comes first, it is not turned round.
    for (const Edge own : {Edge::Far, Edge::Left, Edge::Right, Edge::Near})
        for (const Edge edge : {Edge::Far, Edge::Left, Edge::Right, Edge::Near})
            for (const float angle : {-60.0f, 0.0f, 45.0f}) {
                const Mount m{edge, 0.02f, 0, 0, angle, own};
                const Pose at = mounted(b, m, edge_middle(panel, own));
                const auto found = join_to(b, panel, translation({0.004f, 0.003f, 0}) * at, 0.05f);
                REQUIRE(found);
                CHECK(found->mount.edge == edge);
                CHECK(found->mount.own == own);
                const Pose then = mounted(b, found->mount, edge_middle(panel, own));
                CHECK(length(then.p - at.p) < 0.01f);
                CHECK(length(then.rotate({0, 0, 1}) - at.rotate({0, 0, 1})) < 0.05f);
                CHECK(length(then.rotate({0, 1, 0}) - at.rotate({0, 1, 0})) < 0.05f);
            }
    const auto side = join_to(b, panel, translation({0.2f + 0.1f, 0, 0}), 0.01f);
    REQUIRE(side);
    CHECK(side->mount.edge == Edge::Right);
    CHECK(side->mount.own == Edge::Left);
}

TEST_CASE("boards: arranging by hand") {
    Profile p = parse_profile(file({kTable, {{"id", "stick"}, {"type", "stick_basic"}, {"position", {0.2, 0.2, -0.4}}}, {{"id", "wing"}, {"type", "grid_panel"}, {"position", {0, 0.4, -0.4}}, {"params", {{"columns", 4}, {"rows", 2}}}}}), types());
    Cockpit c(p, types());
    c.seat({});
    c.set_editing(true);
    std::array<HandFrame, 2> hands{};
    const auto bar = [&](int n) {
        Grid g = grid_of(c.instances()[n].params);
        g.joined = c.instances()[n].on >= 0 && c.instances()[n].mount.own == Edge::Near;
        return g.handle();
    };
    const auto world = [&](int n) { return c.world(c.instances()[n]); };
    const auto step = [&] { c.update(hands, kDt); };
    const auto take = [&](Vec3 at) {
        hands[1] = {};
        hands[1].valid = true;
        hands[1].state.palm = hands[1].aim = translation(at);
        hands[1].fingertip = at;
        step();
        hands[1].grip = 1;
        step();
    };
    const auto move = [&](Vec3 by) { hands[1].state.palm.p = hands[1].state.palm.p + by, step(); };
    const auto drop = [&] {
        hands[1].grip = 0;
        step(), step();
        c.take_moved();
    };
    const Vec3 foot = types().at("stick_basic").cells.mount;

    // The stick jumps down to the table once it is close.
    take(world(1).apply(types().at("stick_basic").center));
    move(Vec3{0.2f, -0.46f, -0.4f} - world(1).apply(foot));
    CHECK(c.instances()[1].on == 0);
    CHECK(near(world(1).apply(foot), {0.2f, -0.5f, -0.4f}, 0.006f));
    drop();
    // The plate goes to the nearest edge of the table.
    take(world(2).apply(bar(2)));
    move(Vec3{-0.4f - c.instances()[2].board->half_x - 0.03f, -0.48f, -0.4f} - world(2).p);
    CHECK(c.instances()[2].on == -1);  // not by itself
    REQUIRE(c.seam(1));
    CHECK_FALSE(c.seam(1)->joined);
    const Vec3 ahead = world(2).rotate({0, 0, -1});
    const auto press = [&](int hand) {
        hands[hand].state.lower = true;
        step();
        hands[hand].state.lower = false;
        step();
    };
    press(1);
    CHECK(c.instances()[2].on == 0);
    CHECK(c.instances()[2].mount.edge == Edge::Left);
    CHECK(c.instances()[2].mount.own == Edge::Right);
    CHECK(near(world(2).rotate({0, 0, -1}), ahead));  // it is not turned round
    REQUIRE(c.seam(1));
    CHECK(c.seam(1)->joined);
    const float flat = c.instances()[2].mount.angle;
    move({0.01f, 0.01f, 0});  // a hand is never quite still
    CHECK(c.instances()[2].mount.angle == flat);
    press(1);
    CHECK(c.instances()[2].on == -1);
    press(1);
    CHECK(c.instances()[2].on == 0);
    drop();
    CHECK(c.depth(2) == 1);
    CHECK(c.depth(0) == 0);

    // The bar of the table moves all of it.
    const Vec3 stick = world(1).p, wing = world(2).p, table = world(0).p;
    take(world(0).apply(bar(0)));
    move({0, 0.2f, 0.1f});
    const Vec3 moved = world(0).p - table;
    CHECK(length(moved) > 0.15f);
    CHECK(near(world(1).p - stick, moved));
    CHECK(near(world(2).p - wing, moved));
    CHECK(c.instances()[0].on == -1);  // not onto its own plate
    drop();
    // One hand cannot lift it off: it takes all of it.
    const auto second = [&](Vec3 at, float grip, float trigger = 0) {
        hands[0].valid = true;
        hands[0].state.palm = hands[0].aim = translation(at);
        hands[0].fingertip = at;
        hands[0].grip = grip, hands[0].state.trigger = trigger;
        step();
    };
    const auto handle = [&] { return world(1).apply(types().at("stick_basic").center); };
    take(handle());
    CHECK(c.selected() == 0);
    move({0, 0.1f, 0});
    CHECK(c.instances()[1].on == 0);
    // While that hand has it, the other one can.
    Vec3 at = handle();
    second(at, 0);
    CHECK(c.instances()[1].reachable);
    CHECK_FALSE(c.instances()[0].reachable);
    second(at, 1);
    CHECK(c.selected() == 1);
    second(at + Vec3{0, 0.15f, 0}, 1);
    CHECK(c.instances()[1].on == -1);
    second(at + Vec3{0, 0.15f, 0}, 0);
    second({0, 2, 0}, 0);
    CHECK(c.take_moved() == std::vector<int>{1, 0});  // the table has a new place too

    // A joined panel turns about its joint.
    const auto hinge = [&] { return world(2).apply({c.instances()[2].board->half_x, 0, 0}); };
    c.update(hands, kDt);
    const Vec3 joint = hinge();
    const float was = c.instances()[2].mount.angle;
    at = world(2).apply(bar(2));
    second(at, 0), second(at, 1);
    CHECK(c.selected() == 2);
    const Vec3 arm = inverse(world(0)).rotate(at - joint);  // the joint goes towards and away from the player
    second(joint + world(0).rotate(rotation({0, 0, 1}, -70).rotate(arm)), 1);
    CHECK(c.instances()[2].on == 0);
    CHECK(near(hinge(), joint, 0.002f));
    CHECK(c.instances()[2].mount.angle == Approx(was + 70).epsilon(0.03));
    second({joint.x - 1, joint.y, joint.z}, 1);  // pulling does not part it
    CHECK(c.instances()[2].on == 0);
    // The button does.
    press(0);
    CHECK(c.instances()[2].on == -1);
    at = hands[0].state.palm.p;
    second(at + Vec3{-0.3f, 0.3f, 0}, 1);
    CHECK_FALSE(c.seam(0));
    second(at, 1);
    CHECK(c.instances()[2].on == -1);
    REQUIRE(c.seam(0));
    press(0);
    CHECK(c.instances()[2].on == 0);
    second(at, 0);
    drop();

    // One hand alone that has the whole by its joined panel parts that one and keeps it.
    second({0, 2, 0}, 0);
    take(world(2).apply(bar(2)));
    CHECK(c.selected() == 0);
    const Vec3 desk = world(0).p;
    press(1);
    CHECK(c.selected() == 2);
    CHECK(c.instances()[2].on == -1);
    move({-0.3f, 0.2f, 0});
    CHECK(near(world(0).p, desk, 0.006f));
    drop();
    // A panel that lies free comes to the desk in the hand when that is what goes to it.
    take(world(0).apply(bar(0)));
    move(world(2).p + Vec3{0.4f + c.instances()[2].board->half_x + 0.03f, 0, 0} - world(0).p);
    REQUIRE(c.seam(1));
    press(1);
    CHECK(c.instances()[2].on == 0);
    CHECK(c.instances()[0].on == -1);  // the desk stays the main one
    drop();
}

TEST_CASE("boards: adding, gathering and copying") {
    Profile p = parse_profile(file({kTable}), types());
    for (const char* type : {"stick_basic", "throttle_basic", "button_round"}) {
        add_control(p, type, "table", types());
        CHECK(p.controls.back().board == "table");
    }
    for (int i = 0; i < 4; ++i) add_control(p, "grid_panel", "table", types());
    arrange(p, types());
    std::set<Edge> edges;
    for (const Placement& c : p.controls)
        if (c.type == "grid_panel" && c.id != "table") edges.insert(c.mount.edge);
    CHECK(edges.size() == 4);
    CHECK(edges.count(Edge::None) == 0);
    for (size_t a = 1; a < 4; ++a)
        for (size_t b = a + 1; b < 4; ++b) CHECK(length(p.controls[a].pose.p - p.controls[b].pose.p) > 0.09f);

    add_control(p, "toggle", p.controls.back().id, types());
    arrange(p, types());
    REQUIRE(p.controls.back().slot.column == 0);
    const size_t before = p.controls.size();
    Cockpit c(p, types());
    copy_control(p, 0, c);
    arrange(p, types());
    REQUIRE(p.controls.size() == 2 * before);
    const Vec3 aside = p.controls[before].pose.p - p.controls[0].pose.p;
    CHECK(aside.x > 0.8f);
    for (size_t n = 1; n < before; ++n) {
        const auto twin = std::count_if(p.controls.begin() + before, p.controls.end(), [&](const Placement& o) { return o.type == p.controls[n].type && near(o.pose.p, p.controls[n].pose.p + aside, 0.001f); });
        CHECK_MESSAGE(twin == 1, p.controls[n].id);
    }
    std::set<std::string> targets;
    for (const Binding& b : p.bindings) CHECK_MESSAGE(targets.insert(b.target).second, b.target);

    // An old cockpit gets a table: what is over it stands on it, what is far stays.
    Profile old = parse_profile(file({kTable, {{"id", "stick"}, {"type", "stick_basic"}, {"position", {0.3, -0.45, -0.37}}, {"rotation", {-5, 0, 5}}}, {{"id", "far"}, {"type", "button_round"}, {"position", {0, 0, -0.4}}}}), types());
    CHECK(gather(old, 0, types()) == 1);
    arrange(old, types());
    CHECK(find(old, "stick").board == "table");
    CHECK(find(old, "stick").mount.turn == Approx(-5).epsilon(0.02));
    CHECK(find(old, "far").board.empty());
}

TEST_CASE("boards: a window of the desktop is joined like a panel and keeps its edge there when its shape changes") {
    const json window{{"id", "window"}, {"type", "window_panel"}, {"panel", "table"}, {"edge", "far"}, {"angle", 60}, {"params", {{"width", 0.4}, {"size", 0.8}}}};
    Profile p = parse_profile(file({kTable, window, {{"id", "b"}, {"type", "button_round"}, {"panel", "window"}, {"place", {0, 0, 0}}}}), types());
    CHECK(find(p, "b").board.empty());  // it carries nothing
    Cockpit c(p, types());
    const auto hinge = [&] { return c.instances()[1].pose.apply({0, 0, c.instances()[1].board->half_z}); };
    CHECK(near(hinge(), {0, -0.5f, -0.6f}));
    const float was = c.instances()[1].board->half_z;
    c.fit(1, 1.0f);
    CHECK(c.instances()[1].board->half_z > was * 1.5f);
    CHECK(near(hinge(), {0, -0.5f, -0.6f}));
    c.apply(p);  // a change elsewhere
    CHECK(near(hinge(), {0, -0.5f, -0.6f}));
    CHECK(c.instances()[1].control->carry_bar().center.z < 0);

    add_control(p, "window_panel", "table", types());
    CHECK(p.controls.back().mount.edge == Edge::Left);
    json lying = window;
    lying.erase("edge"), lying["angle"] = 45, lying["place"] = {0.1, -0.1, 0};  // in the middle of the table
    const Profile q = parse_profile(file({kTable, lying}), types());
    CHECK(near(find(q, "window").pose.apply({0, 0, board_of(find(q, "window"), types())->half_z}), {0.1f, -0.5f, -0.5f}));
}

TEST_CASE("boards: the drawing stays within its sphere at every angle") {
    for (const Edge own : {Edge::Near, Edge::Far, Edge::Left, Edge::Right})
    for (float angle = -kMostAngle; angle <= kMostAngle; angle += 15)
        for (const float depth : {10.0f, 100.0f}) {
            const auto board = make_control("grid", {{"layout", "free"}, {"width_cm", 30}, {"depth_cm", depth}});
            board->join(angle, own);
            Decoration d;
            board->decorate(d);
            for (const Block& b : d.blocks)
                for (int corner = 0; corner < 8; ++corner) {
                    const Vec3 v{corner & 1 ? b.half.x : -b.half.x, corner & 2 ? b.half.y : -b.half.y, corner & 4 ? b.half.z : -b.half.z};
                    CHECK(length(b.center + (rotation({0, 1, 0}, b.turn) * rotation({1, 0, 0}, b.tilt)).rotate(v)) < board->radius());
                }
        }
}

TEST_CASE("the template with a table has no faults") {
    for (const Finding& f : check_profile(read_json(kRoot / "templates/table.json"), types())) CHECK_MESSAGE(f.kind == Finding::Kind::Note, f.text);
}
