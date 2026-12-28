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
    for (const auto& [name, value] : m.c->channels()) CHECK(name.starts_with("stick"));  // the game hears nothing of it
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

TEST_CASE("the fingers close round a rod until they touch it, whatever its thickness") {
    // A flat right hand: the fingers along -Z, side by side in X, 4 cm above the axis of the rod.
    std::vector<Pose> rest(bone::kCount);
    for (int finger = 0; finger < 4; ++finger)
        for (int i = 0; i < 5; ++i) rest[bone::kIndex + 5 * finger + i] = translation({0.02f * static_cast<float>(finger), 0, i == 0 ? 0 : -0.05f - 0.03f * static_cast<float>(i)});
    for (int i = 0; i < 4; ++i) rest[bone::kThumb + i] = translation({-0.03f, -0.02f - 0.02f * static_cast<float>(i), -0.02f});
    float before = 1000;
    for (const float radius : {0.033f, 0.015f, 0.005f}) {
        CAPTURE(radius);
        const std::vector<Pose> hand = clasp(rest, {{0, -radius - 0.012f, -0.09f}, {1, 0, 0}, radius, {0, 1, 0}});
        float nearest = 1;
        for (int i = bone::kIndex + 1; i <= bone::kIndexTip; ++i) nearest = std::min(nearest, std::hypot(hand[i].p.y + radius + 0.012f, hand[i].p.z + 0.09f));
        CHECK(nearest > radius + 0.008f);
        CHECK(nearest < radius + 0.02f);
        CHECK(bend_of(hand, bone::kIndex) > 60);
        const float across = length(hand[bone::kIndexTip].p - hand[bone::kIndex + 1].p);
        CHECK(across < before);  // the thinner it is, the more they close
        before = across;
        for (int i = bone::kIndex + 2; i <= bone::kIndexTip; ++i)  // the joints hold together
            CHECK(length(hand[i].p - hand[i - 1].p) == Approx(length(rest[i].p - rest[i - 1].p)).epsilon(0.001));
    }
}

TEST_CASE("the thumb of a hand round a rod never goes through the index finger") {
    std::vector<Pose> rest(bone::kCount);  // a flat hand over the rod, the thumb under the palm
    for (int finger = 0; finger < 4; ++finger)
        for (int i = 0; i < 5; ++i) rest[bone::kIndex + 5 * finger + i] = translation({0.02f * static_cast<float>(finger), 0, i == 0 ? 0 : -0.05f - 0.03f * static_cast<float>(i)});
    const Vec3 thumb[] = {{0.022f, -0.044f, -0.033f}, {-0.005f, -0.05f, -0.063f}, {-0.013f, -0.052f, -0.094f}, {-0.011f, -0.052f, -0.125f}};
    for (int i = 0; i < 4; ++i) rest[bone::kThumb + i] = translation(thumb[i]);
    for (const float radius : {0.004f, 0.006f, 0.01f, 0.015f, 0.02f, 0.033f}) {
        CAPTURE(radius);
        const std::vector<Pose> hand = clasp(rest, {{0, -radius - 0.012f, -0.09f}, {-1, 0, 0}, radius, {0, 1, 0}});
        float nearest = 1;
        const auto along = [&](int first, int n) { return hand[first + n / 10].p + (hand[first + n / 10 + 1].p - hand[first + n / 10].p) * (static_cast<float>(n % 10) / 10); };
        for (int a = 5; a < 30; ++a)
            for (int b = 0; b < 30; ++b) nearest = std::min(nearest, length(along(bone::kThumb, a) - along(bone::kIndex + 1, b)));
        CHECK(nearest > 0.015f);
        for (int i = 1; i < 4; ++i) CHECK(length(hand[bone::kThumb + i].p - hand[bone::kThumb + i - 1].p) == Approx(length(thumb[i] - thumb[i - 1])).epsilon(0.001));
    }
}

TEST_CASE("a rod lies in the palm along the knuckles, in either hand") {
    for (const bool right : {false, true}) {
        CAPTURE(right);
        std::vector<Pose> bones(bone::kCount);  // the wrist behind, the index finger on top, the back of the hand outside
        bones[bone::kWrist] = translation({0, -0.03f, 0.1f});
        for (int finger = 0; finger < 4; ++finger) bones[bone::kIndex + 5 * finger + 1] = translation({0, -0.02f * static_cast<float>(finger), 0});
        const Vec3 up = unit({0.2f, 1, 0.3f}), out = unit(cross(up, {0, 0, 1}));
        const Pose hand = hand_round(bones, right, {{0.3f, 1, -0.4f}, up, 0.03f, out});
        const auto knuckle = [&](int finger) { return hand.apply(bones[bone::kIndex + 5 * finger + 1].p); };
        CHECK(dot(unit(knuckle(0) - knuckle(3)), up) == Approx(1));
        const Vec3 way = (knuckle(1) + knuckle(2)) * 0.5f - Vec3{0.3f, 1, -0.4f};
        CHECK(dot(way, out) == Approx(0.044f));  // the skin of the palm touches it
        CHECK(std::fabs(dot(way, up)) < 0.001f);
    }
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
