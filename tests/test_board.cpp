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

const json kTable{{"id", "table"}, {"type", "table"}, {"position", {0, -0.5, -0.4}}, {"params", {{"width_cm", 80}, {"depth_cm", 40}}}};
const json kWing{{"id", "wing"}, {"type", "plate"}, {"board", "table"}, {"edge", "right"}, {"params", {{"width_cm", 30}, {"depth_cm", 20}, {"angle_deg", 90}}}};

const Placement& find(const Profile& p, const std::string& id) {
    for (const Placement& c : p.controls)
        if (c.id == id) return c;
    throw std::runtime_error("no " + id);
}
bool near(Vec3 a, Vec3 b, float by = 1e-4f) { return length(a - b) < by; }

}  // namespace

TEST_CASE("boards: what stands on a table, on a plate at its edge and on a panel on that plate") {
    // In the wrong order in the file.
    const Profile p = parse_profile(file({{{"id", "button"}, {"type", "button_round"}, {"panel", "grid"}, {"slot", {0, 0}}},
                                          {{"id", "grid"}, {"type", "grid_panel"}, {"board", "wing"}, {"params", {{"columns", 1}, {"rows", 1}}}}, kWing,
                                          {{"id", "stick"}, {"type", "stick_basic"}, {"board", "table"}, {"place", {0.3, 0.05, 90}}}, kTable}), types());
    const Vec3 mount = types().at("stick_basic").cells.mount;
    CHECK(near(find(p, "stick").pose.apply(mount), {0.3f, -0.5f, -0.35f}));
    CHECK(near(find(p, "stick").pose.rotate({0, 0, -1}), {-1, 0, 0}));
    // Upright at the right edge, facing the table.
    CHECK(near(find(p, "wing").pose.p, {0.4f, -0.5f, -0.4f}));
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
    // In a ring, on something that is no board, with an edge for a stick, a table lying on a table, on nothing.
    const auto on = [](const char* id, const char* type, const char* board, const char* edge) {
        json c{{"id", id}, {"type", type}, {"board", board}};
        if (*edge) c["edge"] = edge;
        return c;
    };
    const Profile p = parse_profile(file({on("a", "plate", "b", "far"), on("b", "plate", "a", "far"), on("self", "plate", "self", "far"), kTable, on("stick", "stick_basic", "table", "left"),
                                          on("flat", "table", "table", ""), on("lost", "button_round", "nowhere", ""), on("odd", "button_round", "stick", "")}), types());
    CHECK(find(p, "a").board.empty() != find(p, "b").board.empty());
    for (const char* id : {"self", "stick", "flat", "lost", "odd"}) CHECK_MESSAGE(find(p, id).board.empty(), id);
    CHECK_THROWS(parse_profile(file({kTable, on("w", "plate", "table", "top")}), types()));

    // Not beyond the edges, and the check says so.
    const json far_out = file({kTable, {{"id", "stick"}, {"type", "stick_basic"}, {"board", "table"}, {"place", {2, 0, 0}}}});
    CHECK(find(parse_profile(far_out, types()), "stick").mount.x == Approx(0.4f));
    const auto found = check_profile(far_out, types());
    CHECK(std::any_of(found.begin(), found.end(), [](const Finding& f) { return f.text.find("outside of \"table\"") != std::string::npos; }));

    for (const json& params : {json{{"width_cm", 200}}, json{{"depth_cm", 1}}, json{{"size", 0.8}}, json{{"form", "round"}}, json{{"form", "plate"}, {"angle_deg", 100}}})
        CHECK_THROWS(make_control("board", params));
}

TEST_CASE("boards: how something is turned survives being laid on the surface") {
    for (const float angle : {-90.0f, -45.0f, 0.0f, 45.0f, 90.0f}) {
        CAPTURE(angle);
        const Board b = board_of(json{{"form", "plate"}, {"width_cm", 40}, {"depth_cm", 30}, {"angle_deg", angle}});
        for (const float turn : {0.0f, 60.0f, -150.0f}) {
            const Mount m{Edge::None, 0.1f, -0.05f, turn};
            const Vec3 foot{0.01f, -0.02f, 0};
            const auto back = place_on(b, mounted(b, m, foot), foot, 0.01f);
            REQUIRE(back);
            CHECK(back->x == Approx(m.x));
            CHECK(back->z == Approx(m.z));
            CHECK(std::fabs(std::remainder(back->turn - turn, 360.0f)) < 0.1f);
        }
        // Held level over it, as it comes from a table.
        const auto level = place_on(b, translation(b.face().p), {}, 0.01f);
        REQUIRE(level);
        CHECK(std::fabs(level->turn) < 0.1f);
        for (const Edge edge : {Edge::Far, Edge::Left, Edge::Right, Edge::Near}) {
            const auto joined = join_to(b, mounted(b, {edge, 0.04f}, {}), {}, 0.01f);
            REQUIRE(joined);
            CHECK(joined->edge == edge);
            CHECK(joined->x == Approx(0.04f));
        }
    }
}

TEST_CASE("boards: arranging by hand") {
    Profile p = parse_profile(file({kTable, {{"id", "stick"}, {"type", "stick_basic"}, {"position", {0.2, 0.2, -0.4}}}, {{"id", "wing"}, {"type", "plate"}, {"position", {0, 0.4, -0.4}}}}), types());
    Cockpit c(p, types());
    c.seat({});
    c.set_editing(true);
    std::array<HandFrame, 2> hands{};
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
    take(world(2).apply(c.instances()[2].board->bar()));
    move(Vec3{-0.43f, -0.48f, -0.4f} - world(2).p);
    CHECK(c.instances()[2].on == 0);
    CHECK(c.instances()[2].mount.edge == Edge::Left);
    drop();
    CHECK(c.layer(2) > c.layer(0));
    CHECK(c.layer(1) == 0);

    // The bar of the table moves all of it.
    const Vec3 stick = world(1).p, wing = world(2).p, table = world(0).p;
    take(world(0).apply(c.instances()[0].board->bar()));
    move({0, 0.2f, 0.1f});
    const Vec3 moved = world(0).p - table;
    CHECK(length(moved) > 0.15f);
    CHECK(near(world(1).p - stick, moved));
    CHECK(near(world(2).p - wing, moved));
    CHECK(c.instances()[0].on == -1);  // not onto its own plate
    drop();
    // And lifted off it is on its own again.
    take(world(1).apply(types().at("stick_basic").center));
    move({0, 0.15f, 0});
    CHECK(c.instances()[1].on == -1);
    drop();
}

TEST_CASE("boards: adding, gathering and copying") {
    Profile p = parse_profile(file({kTable}), types());
    for (const char* type : {"stick_basic", "throttle_basic", "button_round"}) {
        add_control(p, type, "table", types());
        CHECK(p.controls.back().board == "table");
    }
    for (int i = 0; i < 4; ++i) add_control(p, "plate", "table", types());
    arrange(p, types());
    std::set<Edge> edges;
    for (const Placement& c : p.controls)
        if (c.type == "plate") edges.insert(c.mount.edge);
    CHECK(edges.size() == 4);
    CHECK(edges.count(Edge::None) == 0);
    for (size_t a = 1; a < 4; ++a)
        for (size_t b = a + 1; b < 4; ++b) CHECK(length(p.controls[a].pose.p - p.controls[b].pose.p) > 0.09f);

    add_control(p, "grid_panel", p.controls.back().id, types());
    add_control(p, "toggle", p.controls.back().id, types());
    arrange(p, types());
    REQUIRE(p.controls.back().panel == "grid");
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

TEST_CASE("boards: the drawing stays within its sphere at every angle") {
    for (float angle = -90; angle <= 90; angle += 15)
        for (const float depth : {10.0f, 100.0f}) {
            const auto board = make_control("board", {{"form", "plate"}, {"width_cm", 30}, {"depth_cm", depth}, {"angle_deg", angle}});
            Decoration d;
            board->decorate(d);
            for (const Block& b : d.blocks)
                for (int corner = 0; corner < 8; ++corner) {
                    const Vec3 v{corner & 1 ? b.half.x : -b.half.x, corner & 2 ? b.half.y : -b.half.y, corner & 4 ? b.half.z : -b.half.z};
                    CHECK(length(b.center + rotation({1, 0, 0}, b.tilt).rotate(v) - *board->middle()) < board->radius());
                }
        }
}

TEST_CASE("the template with a table has no faults") {
    for (const Finding& f : check_profile(read_json(kRoot / "templates/table.json"), types())) CHECK_MESSAGE(f.kind == Finding::Kind::Note, f.text);
}
