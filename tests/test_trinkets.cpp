#include <doctest.h>

#include "core/hand.h"
#include "editor/changes.h"
#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;

// A joystick on the right, a tree and a mug on the left.
struct Mood {
    Profile profile;
    std::unique_ptr<Cockpit> c;
    std::array<HandFrame, 2> hands;

    explicit Mood(const Pose& tree = translation({-0.3f, -0.4f, -0.5f}), const json& params = json::object()) {
        profile.controls = {{"stick", "stick_basic", translation({0.3f, -0.5f, -0.4f}), json::object()},
                            {"tree", "christmas_tree", tree, params},
                            {"mug", "coffee_mug", translation({-0.4f, -0.5f, -0.2f}), json::object()}};
        c = std::make_unique<Cockpit>(profile, load_control_types(kRoot / "assets/controls"));
        c->seat({});
        for (HandFrame& h : hands) h.valid = true, h.state.palm = h.aim = translation({0, 5, 0}), h.fingertip = {0, 5, 0};
        step();
    }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) c->update(hands, 1 / 72.0f);
    }
    const IControl& control(int n) const { return *c->instances()[n].control; }
    void take(int n, int hand) {
        const auto& i = c->instances()[n];
        hands[hand].state.palm = translation(c->world(i).apply(i.control->grip_near({}, hand).center));
        hands[hand].grip = 0;
        step();
        hands[hand].grip = 1;
        step();
        REQUIRE(c->held_by(hand) == n);
    }
    // Where the top of the tree is, from its place at rest, in the world.
    Vec3 top() const {
        const Vec3 star{0, 0.128f, 0};
        const Pose at = c->world(c->instances()[1]);
        return at.apply(control(1).part("tree").apply(star)) - at.apply(star);
    }
};

}  // namespace

TEST_CASE("trinkets: the tree is thrown outwards in a turn and comes to rest again") {
    Mood m;
    m.step(100);
    CHECK(length(m.top()) == 0);
    m.take(0, 1);
    m.hands[1].state.palm = m.hands[1].state.palm * rotation({0, 0, 1}, -20);  // to the right
    m.step(8);
    const float early = m.top().x;
    CHECK(early < -0.005f);
    m.step(300);
    CHECK(m.top().x < -0.02f);
    CHECK(std::fabs(m.top().z) < 0.002f);
    CHECK(m.control(1).part("base") == Pose{});
    m.hands[1].grip = 0;
    m.step(20);
    CHECK(m.top().x > 0);  // over the middle, like on a spring
    m.step(400);
    CHECK(length(m.top()) == 0);

    m.take(0, 1);
    m.hands[1].state.palm = m.hands[1].state.palm * rotation({1, 0, 0}, 20);  // nose up
    m.step(300);
    CHECK(m.top().z > 0.02f);
}

TEST_CASE("trinkets: which way the tree is turned does not matter, and it may stand still") {
    Mood turned(translation({-0.3f, -0.4f, -0.5f}) * rotation({0, 1, 0}, 90)), still(translation({-0.3f, -0.4f, -0.5f}), {{"swing_deg", 0}});
    for (Mood* m : {&turned, &still}) {
        m->take(0, 1);
        m->hands[1].state.palm = m->hands[1].state.palm * rotation({0, 0, 1}, -20);
        m->step(300);
    }
    CHECK(turned.top().x < -0.02f);
    CHECK(length(still.top()) < 0.001f);
    CHECK_THROWS(make_control("swinging", {{"moving_node", "tree"}, {"pivot", {0, 0, 0}}, {"touch", {{"center", {0, 0, 0}}, {"half", {0.01, 0.01}}}}, {"swing_deg", 90}}));
}

TEST_CASE("trinkets: what hangs swings the other way at its lower end; a finger flicks it") {
    const auto hangs = make_control("swinging", load_control_types(kRoot / "assets/controls").at("mistletoe").params);
    for (int i = 0; i < 400; ++i) hangs->sway({1, 0, 0}), hangs->tick(1 / 72.0f);
    CHECK(hangs->part("sprig").apply({0, -0.08f, 0}).x > 0.02f);
    CHECK(std::fabs(hangs->part("sprig").apply({0, -0.012f, 0}).x) < 0.001f);

    Mood m;
    const Vec3 star = m.c->world(m.c->instances()[1]).apply(m.control(1).pads()[0].center);
    for (const float height : {0.03f, -0.004f, 0.03f}) m.hands[0].fingertip = star + Vec3{0, height, 0}, m.step();
    m.hands[0].fingertip = {0, 5, 0};
    m.step(10);
    CHECK(length(m.top()) > 0.005f);
    m.step(400);
    CHECK(length(m.top()) == 0);
}

TEST_CASE("trinkets: the mug goes with the hand and returns to its holder") {
    Mood m;
    CHECK_FALSE(m.control(2).away());
    for (int hand = 0; hand < 2; ++hand) {
        CAPTURE(hand);
        m.take(2, hand);
        CHECK(m.control(2).part("mug").p == Vec3{});  // not until the hand moves
        const Vec3 way{0.2f, 0.35f, 0.15f};
        m.hands[hand].state.palm.p = m.hands[hand].state.palm.p + way;
        m.step();
        CHECK(length(m.control(2).part("mug").p - way) < 0.001f);
        CHECK(m.control(2).part("base") == Pose{});
        REQUIRE(m.control(2).away());
        CHECK(length(m.control(2).away()->center - way) < 0.1f);
        CHECK(length(m.c->shown_palm(hand).p - m.hands[hand].state.palm.p) < 0.001f);

        m.hands[hand].grip = 0;
        m.step();
        m.hands[hand].state.palm.p = {0, 5, 0};
        float before = length(m.control(2).part("mug").p);
        m.step(10);
        CHECK(length(m.control(2).part("mug").p) < before);
        CHECK(m.control(2).away());  // still on its way
        m.step(60);
        CHECK(m.control(2).part("mug") == Pose{});
        CHECK_FALSE(m.control(2).away());
    }
    CHECK(m.c->channels().count("stick.x") == 1);
    for (const auto& [name, value] : m.c->channels()) CHECK(name.rfind("stick", 0) == 0);  // the game hears nothing of it
}

TEST_CASE("trinkets: the mug can be caught on its way back; the coffee stays level in it") {
    Mood m;
    m.take(2, 0);
    m.hands[0].state.palm.p = m.hands[0].state.palm.p + Vec3{0.3f, 0.3f, 0};
    m.step();
    m.hands[0].grip = 0;
    m.step(12);
    const Pose on_the_way = m.control(2).part("mug");
    m.take(2, 0);
    CHECK(length(m.control(2).part("mug").p - on_the_way.p) < 0.06f);

    m.hands[0].state.palm = m.hands[0].state.palm * rotation({0, 0, 1}, 6);
    m.step();
    const Vec3 up{0, 1, 0};
    CHECK(m.control(2).part("mug").rotate(up).y < 0.996f);
    CHECK(m.control(2).part("liquid").rotate(up).y > 0.9999f);
}

TEST_CASE("a share of a turn") {
    const Pose turn = rotation({0, 0.6f, 0.8f}, 100);
    const Vec3 v{0.3f, -0.2f, 0.9f};
    CHECK(length(part_of_turn(turn, 1).rotate(v) - turn.rotate(v)) < 1e-4f);
    CHECK(length(part_of_turn(turn, 0.25f).rotate(v) - rotation({0, 0.6f, 0.8f}, 25).rotate(v)) < 1e-4f);
    CHECK(part_of_turn({}, 0.5f) == Pose{});
    CHECK(length(part_of_turn(rotation({1, 0, 0}, 180), 1).rotate(v) - rotation({1, 0, 0}, 180).rotate(v)) < 1e-3f);
}

TEST_CASE("the fingers are opened round something thick") {
    std::vector<Pose> rest(bone::kCount), fist;
    for (int i = 0; i < bone::kCount; ++i) rest[i] = translation({0, 0, -0.01f * static_cast<float>(i)});
    fist = rest;
    for (int i = bone::kThumb; i < bone::kCount; ++i) fist[i].p = {0, -0.05f, 0};
    std::vector<Pose> hand = fist;
    loosen_hand(hand, rest, 0.5f);
    CHECK(hand[bone::kIndexTip].p.y == Approx(-0.025f));
    CHECK(hand[bone::kWrist] == fist[bone::kWrist]);
}

TEST_CASE("trinkets stand on panels, in cells and anywhere on a table, and are taken from there") {
    const auto types = load_control_types(kRoot / "assets/controls");
    for (const char* layout : {"cells", "free"})
        for (const char* trinket : {"coffee_mug", "drink_can", "christmas_tree", "mistletoe"}) {
            CAPTURE(layout);
            CAPTURE(trinket);
            Profile p;
            p.controls = {{"table", "grid_panel", translation({0, -0.5f, -0.4f}) * rotation({1, 0, 0}, 20), std::string(layout) == "free" ? json{{"layout", "free"}, {"width_cm", 60}, {"depth_cm", 40}} : json{{"columns", 4}, {"rows", 3}}}};
            const int n = add_control(p, trinket, "table", types);
            Cockpit c(parse_profile(json::parse(to_text(p), nullptr, true, true), types), types);
            c.seat({});
            CHECK((c.instances()[n].panel == 0 || c.instances()[n].on == 0));
            const Pose at = c.world(c.instances()[n]), panel = c.world(c.instances()[0]);
            CHECK(length(at.rotate({0, 1, 0}) - panel.rotate({0, 1, 0})) < 0.001f);
            CHECK(std::fabs((inverse(panel) * at).p.y) < 0.02f);

            const GripPoint grip = c.instances()[n].control->grip();
            if (grip.radius <= 0) continue;
            std::array<HandFrame, 2> hands;
            hands[1].valid = true;
            hands[1].state.palm = translation(at.apply(grip.center));
            c.update(hands, 0.01f);
            hands[1].grip = 1;
            c.update(hands, 0.01f);
            CHECK(c.held_by(1) == n);
            hands[1].state.palm.p.y += 0.3f;
            c.update(hands, 0.01f);
            CHECK(length(at.apply(c.instances()[n].control->part("mug").p) - at.p - Vec3{0, 0.3f, 0}) < 0.001f);
        }
}
