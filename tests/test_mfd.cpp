#include <doctest.h>

#include "interact/cockpit.h"

using namespace anycockpit;

namespace {
const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;

std::unique_ptr<IControl> mfd(const nlohmann::json& changes = nlohmann::json::object()) {
    auto params = load_control_types(kRoot / "assets/controls").at("mfd_panel").params;
    params.merge_patch(changes);
    return make_control("mfd", params);
}
std::vector<std::string> names(int from, int to) {
    std::vector<std::string> all(20);
    for (int n = from; n <= to; ++n) all[static_cast<size_t>(n - 1)] = "N" + std::to_string(n);
    return all;
}
}  // namespace

TEST_CASE("mfd: twenty keys, clockwise from the far left corner, none under two pads") {
    const auto c = mfd();
    const auto& pads = c->pads();
    REQUIRE(pads.size() == 20);
    CHECK((pads[0].center.x < -0.04f && pads[0].center.z < -0.07f));
    CHECK((pads[4].center.x > 0.04f && pads[4].center.z < -0.07f));
    CHECK((pads[5].center.x > 0.07f && pads[5].center.z < -0.04f));
    CHECK((pads[9].center.x > 0.07f && pads[9].center.z > 0.04f));
    CHECK((pads[10].center.x > 0.04f && pads[10].center.z > 0.07f));
    CHECK((pads[15].center.x < -0.07f && pads[15].center.z > 0.04f));
    CHECK((pads[19].center.x < -0.07f && pads[19].center.z < -0.04f));
    for (size_t a = 0; a < pads.size(); ++a)
        for (size_t b = 0; b < a; ++b)
            CHECK((std::fabs(pads[a].center.x - pads[b].center.x) >= pads[a].half_x + pads[b].half_x || std::fabs(pads[a].center.z - pads[b].center.z) >= pads[a].half_z + pads[b].half_z));
}

TEST_CASE("mfd: a finger presses the key under it") {
    Profile p;
    p.controls = {{"mfd", "mfd_panel", translation({0, -0.3f, -0.4f}), nlohmann::json::object()}};
    Cockpit c(p, load_control_types(kRoot / "assets/controls"));
    std::array<HandFrame, 2> hands{};
    hands[1].valid = true;
    hands[1].aim = hands[1].state.palm = translation({0, 5, 0});
    for (int n = 0; n < 20; ++n) {
        const Vec3 at = c.world(c.instances()[0]).apply(c.instances()[0].control->pads()[static_cast<size_t>(n)].center);
        for (const float y : {0.03f, 0.01f, -0.002f}) hands[1].fingertip = at + Vec3{0, y, 0}, c.update(hands, 0.01f);
        for (int k = 0; k < 20; ++k) CHECK(c.channels().at("mfd.btn_" + std::to_string(k + 1)).value == (k == n ? 1 : 0));
        for (const float y : {0.03f, 0.1f}) hands[1].fingertip = at + Vec3{0, y, 0}, c.update(hands, 0.01f);
        CHECK(c.channels().at("mfd.btn_" + std::to_string(n + 1)).value == 0);
    }
}

TEST_CASE("mfd: names take their room from the picture, only on their side") {
    const Screen bare = *mfd()->screen();
    CHECK(bare.center.x == doctest::Approx(0));
    CHECK(bare.half_x > 0.07f);
    const Screen right = *mfd({{"marks", names(6, 10)}})->screen();
    CHECK(right.half_x < bare.half_x - 0.01f);
    CHECK(right.half_z == doctest::Approx(bare.half_z));
    CHECK(right.center.x < -0.01f);
    CHECK(right.center.x - right.half_x == doctest::Approx(-bare.half_x));
    const Screen all = *mfd({{"marks", names(1, 20)}})->screen();
    CHECK(length(all.center - bare.center) < 1e-5f);
    Decoration d;
    mfd({{"marks", names(1, 20)}, {"label", "NAV"}})->decorate(d);
    CHECK(d.labels.size() == 21);
    CHECK(mfd({{"part", "left"}})->screen()->part == Screen::Part::Left);
    CHECK_THROWS(mfd({{"part", "top"}}));
}

TEST_CASE("mfd: a window covers the whole display, names or not") {
    const Screen bare = *mfd()->screen(), window = *mfd({{"marks", names(1, 20)}, {"window", "a.exe"}})->screen();
    CHECK(window.half_x == doctest::Approx(bare.half_x));
    CHECK(window.half_z == doctest::Approx(bare.half_z));
    CHECK(window.fill);
    const Shown full = fitted(window, 16 / 9.0f);
    CHECK(full.half_x == doctest::Approx(window.half_x));
    CHECK(full.half_z == doctest::Approx(window.half_z));
    CHECK(full.region[0] == doctest::Approx((1 - full.region[2]) / 2));  // the middle of it
    CHECK(full.region[3] == 1);
    // Nothing is stretched.
    CHECK(16 / 9.0f * full.region[2] / full.region[3] == doctest::Approx(full.half_x / full.half_z));
    const Shown tall = fitted(window, 0.5f);
    CHECK(tall.region[2] == 1);
    CHECK(0.5f / tall.region[3] == doctest::Approx(tall.half_x / tall.half_z));

    const Shown half = fitted(*mfd({{"window", "a.exe"}, {"part", "right"}})->screen(), 32 / 9.0f);
    CHECK(half.region[0] >= 0.5f);
    CHECK(half.region[0] + half.region[2] <= 1.0001f);
    const Shown whole = fitted(*mfd({{"window", "a.exe"}, {"picture", "whole"}})->screen(), 16 / 9.0f);
    CHECK(whole.half_x / whole.half_z == doctest::Approx(16 / 9.0f));
    CHECK(whole.region[2] == 1);
    CHECK_THROWS(mfd({{"picture", "round"}}));
}

TEST_CASE("mfd: an open one has nothing in the middle, unless it shows a window") {
    const auto over_middle = [](const nlohmann::json& changes) {
        Decoration d;
        mfd(changes)->decorate(d);
        return std::count_if(d.blocks.begin(), d.blocks.end(), [](const Block& b) { return std::fabs(b.center.x) < b.half.x && std::fabs(b.center.z) < b.half.z; }) + std::count_if(d.labels.begin(), d.labels.end(), [](const Label& l) { return l.text == "NAV"; });
    };
    CHECK(over_middle({{"label", "NAV"}}) == 3);
    CHECK(over_middle({{"label", "NAV"}, {"middle", "open"}}) == 0);
    CHECK(over_middle({{"label", "NAV"}, {"middle", "open"}, {"window", "a.exe"}}) == 3);
    CHECK_THROWS(mfd({{"middle", "glass"}}));
}

namespace {
struct Two {  // hands that arrange
    Cockpit c;
    std::array<HandFrame, 2> hands{};
    explicit Two(const Profile& p) : c(p, load_control_types(kRoot / "assets/controls")) { c.set_editing(true); }
    void put(int hand, Vec3 at, float grip) {
        hands[hand].valid = true, hands[hand].grip = grip;
        hands[hand].state.palm = hands[hand].aim = translation(at);
        hands[hand].fingertip = at;
    }
    void both(Vec3 left, Vec3 right, float grip = 1) { put(0, left, grip), put(1, right, grip), c.update(hands, 0.01f); }
};
}  // namespace

TEST_CASE("stretch: an MFD grows between two hands and keeps its middle and tilt") {
    Profile p;
    p.controls = {{"mfd", "mfd_panel", translation({0, 0, -0.4f}) * rotation({1, 0, 0}, 0), nlohmann::json::object()}};
    Two t(p);
    t.c.set_snap(false);
    t.both({-0.11f, 0, -0.4f}, {0.11f, 0, -0.4f}, 0);
    t.both({-0.11f, 0, -0.4f}, {0.11f, 0, -0.4f});
    t.both({-0.165f, 0, -0.4f}, {0.165f, 0, -0.4f});
    const auto& i = t.c.instances()[0];
    CHECK(i.size == doctest::Approx(1.5f));
    CHECK(length(i.pose.p - Vec3{0, 0, -0.4f}) < 1e-4f);
    t.both({-0.065f, 0.1f, -0.4f}, {0.265f, 0.1f, -0.4f});  // both together carry it
    CHECK(length(i.pose.p - Vec3{0.1f, 0.1f, -0.4f}) < 1e-4f);
    t.both({-3, 0, -0.4f}, {3, 0, -0.4f});
    CHECK(i.size == doctest::Approx(2.0f));
    t.both({-0.01f, 0, -0.4f}, {0.01f, 0, -0.4f});
    CHECK(i.size == doctest::Approx(0.6f));
    // One lets go: it stays, whatever the other does.
    t.put(0, {-0.01f, 0, -0.4f}, 0), t.c.update(t.hands, 0.01f);
    CHECK(t.c.take_moved() == std::vector<int>{0});
    const Vec3 was = i.pose.p;
    t.put(1, {0.5f, 0.5f, -0.4f}, 1), t.c.update(t.hands, 0.01f);
    CHECK(length(i.pose.p - was) < 1e-6f);
    CHECK(t.c.take_moved().empty());
}

TEST_CASE("stretch: a panel takes what is in its cells along, and a lost hand ends it") {
    Profile p;
    p.controls = {{"g", "grid_panel", translation({0, 0, -0.4f}), {{"columns", 4}, {"rows", 2}}}, {"b", "button_round", {}, nlohmann::json::object()}};
    p.controls[1].panel = "g", p.controls[1].slot = {3, 0};
    arrange(p, load_control_types(kRoot / "assets/controls"));
    Two t(p);
    const float corner = t.c.instances()[1].pose.p.x;
    t.both({-0.12f, 0, -0.4f}, {0.12f, 0, -0.44f}, 0);
    t.both({-0.12f, 0, -0.4f}, {0.12f, 0, -0.44f});  // the right one is at the button, but over the edge
    t.both({-0.18f, 0, -0.4f}, {0.18f, 0, -0.46f});
    CHECK(t.c.instances()[1].panel == 0);
    CHECK(t.c.instances()[0].size == doctest::Approx(1.5f));
    CHECK(t.c.instances()[1].size == doctest::Approx(1.5f));
    CHECK(t.c.instances()[1].pose.p.x - t.c.instances()[0].pose.p.x == doctest::Approx(corner * 1.5f));
    t.hands[1].valid = false;
    t.c.update(t.hands, 0.01f);
    CHECK(t.c.take_moved() == std::vector<int>{0});
}
