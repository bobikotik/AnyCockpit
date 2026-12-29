#include <doctest.h>

#include <fstream>
#include <functional>
#include <iterator>

#include "controls/head.h"
#include "core/keys.h"
#include "core/steps.h"
#include "core/grid.h"
#include "interact/cockpit.h"

using namespace anycockpit;
using doctest::Approx;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;

Cockpit hotas() {
    return Cockpit(parse_profile(read_json(kRoot / "tests/profiles/hotas.json")), load_control_types(kRoot / "assets/controls"));
}

const Cockpit::Instance& find(const Cockpit& c, const std::string& id) {
    for (const auto& i : c.instances())
        if (i.id == id) return i;
    throw std::runtime_error("no " + id);
}

HandFrame at_grip(const Cockpit& c, const std::string& id, float grip) {
    const auto& i = find(c, id);
    HandFrame f;
    f.valid = true;
    f.grip = grip;
    f.state.palm = translation(c.world(i).apply(i.control->grip().center)) * rotation({1, 0, 0}, -30);
    return f;
}

// Turns the hand about the axes of a control whose seat is turned `heading` degrees to the left.
Pose turned(const Pose& palm, const Pose& turn, float heading) {
    const Pose seat = rotation({0, 1, 0}, heading);
    Pose r = seat * turn * inverse(seat) * palm;
    r.p = palm.p;
    return r;
}

constexpr float kDt = 1 / 72.0f;

}  // namespace

TEST_CASE("every shipped control and profile loads") {
    const auto types = load_control_types(kRoot / "assets/controls");
    CHECK(types.size() >= 2);
    for (const auto& [name, type] : types) {
        CAPTURE(name);
        CHECK_NOTHROW(make_control(type.behavior, type.params));
        CHECK(std::filesystem::exists(type.model));
    }
    for (const auto& entry : std::filesystem::directory_iterator(kRoot / "templates")) {
        if (entry.path().extension() != ".json") continue;
        CAPTURE(entry.path().string());
        const Profile p = parse_profile(read_json(entry.path()));
        const Channels channels = Cockpit(p, types).channels();
        for (const Binding& b : p.bindings) {
            CAPTURE(b.channel);
            CHECK(channels.count(b.channel) == 1);
        }
    }
}

TEST_CASE("profile errors are reported") {
    CHECK_THROWS(parse_profile(json{{"version", 99}}));
    const json control = {{"id", "a"}, {"type", "stick_basic"}, {"position", {0, 0, 0}}};
    const json twice = {{"version", 1}, {"name", "x"}, {"controls", {control, control}}, {"bindings", json::array()}};
    CHECK_THROWS(parse_profile(twice));
    CHECK_THROWS(make_control("nonsense", json::object()));
}

TEST_CASE("stick: grab, deflect, buttons, release") {
    Cockpit c = hotas();
    c.seat(translation({0, 1.2f, 0}) * rotation({0, 1, 0}, 35));
    std::array<HandFrame, 2> hands;
    hands[1] = at_grip(c, "stick", 0);
    c.update(hands, kDt);
    CHECK(find(c, "stick").reachable);
    CHECK(c.held_by(1) == -1);

    hands[1].grip = 1;
    c.update(hands, kDt);
    REQUIRE(find(c, "stick").holder == 1);
    CHECK(c.take_haptic(1).strength > 0);
    CHECK(c.channels()["stick.x"].value == 0);  // the hand was tilted 30 degrees at the grab: still centred

    const Pose neutral = hands[1].state.palm;
    hands[1].state.palm = turned(neutral, rotation({0, 0, 1}, -25), 35);
    hands[1].state.trigger = 1;
    hands[1].state.stick_y = 1;
    c.update(hands, kDt);
    Channels ch = c.channels();
    CHECK(ch["stick.x"].value == Approx(1).epsilon(0.02));
    CHECK(ch["stick.y"].value == 0);
    CHECK(ch["stick.trigger"].value == 1);
    CHECK(ch["stick.mini_y"].value == Approx(1));
    CHECK(ch["throttle.trigger"].value == 0);

    hands[1].state.palm = turned(neutral, rotation({1, 0, 0}, 25), 35);  // pulled back
    c.update(hands, kDt);
    CHECK(c.channels()["stick.y"].value == Approx(1).epsilon(0.02));
    // The top of the handle moves towards the pilot (+Z of the control).
    CHECK(find(c, "stick").control->grip().center.z > 0.03f);

    hands[1].state.palm = turned(neutral, rotation({0, 1, 0}, -30), 35);  // clockwise
    c.update(hands, kDt);
    CHECK(c.channels()["stick.twist"].value == Approx(1).epsilon(0.02));
    CHECK(c.channels()["stick.x"].value == 0);

    hands[1].grip = 0;
    c.update(hands, kDt);
    ch = c.channels();
    CHECK(ch["stick.y"].value == 0);
    CHECK(ch["stick.trigger"].value == 0);
    CHECK(c.held_by(1) == -1);
}

TEST_CASE("throttle keeps its value and has no dead travel at the end stop") {
    Cockpit c = hotas();
    c.seat({});
    std::array<HandFrame, 2> hands;
    hands[0] = at_grip(c, "throttle", 0);
    c.update(hands, kDt);
    hands[0].grip = 1;
    c.update(hands, kDt);
    hands[0].state.palm.p.z -= 0.08f;
    c.update(hands, kDt);
    CHECK(c.channels()["throttle.value"].value == Approx(0.5f));
    c.take_haptic(0);
    hands[0].state.palm.p.z -= 0.3f;  // far beyond the stop
    c.update(hands, kDt);
    CHECK(c.channels()["throttle.value"].value == Approx(1));
    CHECK(c.take_haptic(0).strength > 0);
    hands[0].state.palm.p.z += 0.04f;
    c.update(hands, kDt);
    CHECK(c.channels()["throttle.value"].value == Approx(0.75f));
    hands[0].grip = 0;
    c.update(hands, kDt);
    CHECK(c.channels()["throttle.value"].value == Approx(0.75f));
}

TEST_CASE("tracking: a glitch is ignored, a real loss releases") {
    Cockpit c = hotas();
    std::array<HandFrame, 2> hands;
    hands[1] = at_grip(c, "stick", 0);
    c.update(hands, kDt);
    hands[1].grip = 1;
    c.update(hands, kDt);
    hands[1].state.palm = turned(hands[1].state.palm, rotation({0, 0, 1}, -25), 0);
    c.update(hands, kDt);
    hands[1].valid = false;
    c.update(hands, 0.1f);
    CHECK(c.channels()["stick.x"].value > 0.9f);
    c.update(hands, 0.2f);
    CHECK(c.channels()["stick.x"].value == 0);
    CHECK(c.held_by(1) == -1);
}

TEST_CASE("tracking: a hand without a controller may be lost for longer") {
    Cockpit c = hotas();
    std::array<HandFrame, 2> hands;
    hands[1] = at_grip(c, "stick", 0);
    hands[1].bare = true;
    c.update(hands, kDt);
    hands[1].grip = 1;
    c.update(hands, kDt);
    hands[1].valid = false;
    for (int i = 0; i < 7; ++i) c.update(hands, 0.1f);
    CHECK(c.held_by(1) >= 0);
    for (int i = 0; i < 2; ++i) c.update(hands, 0.1f);
    CHECK(c.held_by(1) == -1);
}

TEST_CASE("a squeezed hand passing by does not grab, and one control has one holder") {
    Cockpit c = hotas();
    std::array<HandFrame, 2> hands;
    hands[1].valid = true;
    hands[1].grip = 1;
    hands[1].state.palm = translation({0, 5, 0});
    c.update(hands, kDt);
    hands[1] = at_grip(c, "stick", 1);
    c.update(hands, kDt);
    CHECK(c.held_by(1) == -1);
    hands[1].grip = 0;
    c.update(hands, kDt);
    hands[1].grip = 1;
    c.update(hands, kDt);
    CHECK(c.held_by(1) >= 0);
    hands[0] = at_grip(c, "stick", 0);
    c.update(hands, kDt);
    hands[0].grip = 1;
    c.update(hands, kDt);
    CHECK(c.held_by(0) == -1);
}

TEST_CASE("routing") {
    Channels ch;
    ch["a.x"] = {ChannelKind::Axis, -0.5f};
    ch["a.t"] = {ChannelKind::Slider, 0.25f};
    ch["a.b"] = {ChannelKind::Button, 1};
    ch["a.c"] = {ChannelKind::Button, 0};
    OutputState s = route({{"a.x", "vjoy:1:axis:X", true}, {"a.t", "vjoy:1:axis:Z"}, {"a.c", "vjoy:1:button:1"},
                           {"a.b", "vjoy:1:button:1"}, {"a.b", "key:LCtrl+G"}, {"gone", "vjoy:1:button:2"}, {"a.b", "bad"}}, ch);
    CHECK(s["vjoy"]["1:axis:X"] == 0.5f);
    CHECK(s["vjoy"]["1:axis:Z"] == -0.5f);
    CHECK(s["vjoy"]["1:button:1"] == 1);
    CHECK(s["vjoy"]["1:button:2"] == 0);
    CHECK(s["key"]["LCtrl+G"] == 1);
}

namespace {

// The hand high above everything, pointing up.
HandFrame idle() {
    HandFrame f;
    f.valid = true;
    f.state.palm = f.aim = translation({0, 3, 0}) * rotation({1, 0, 0}, 90);
    f.fingertip = {0, 3, 0};
    return f;
}

Pose aim_at(const Cockpit& c, const std::string& id, size_t pad) {
    const auto& i = find(c, id);
    return c.world(i) * translation(i.control->pads().at(pad).center + Vec3{0, 0.4f, 0}) * rotation({1, 0, 0}, -90);
}

Vec3 above(const Cockpit& c, const std::string& id, size_t pad, float height) {
    const auto& i = find(c, id);
    return c.world(i).apply(i.control->pads().at(pad).center + Vec3{0, height, 0});
}

size_t key(const Cockpit& c, const std::string& name) {
    const auto bindings = find(c, "keyboard").control->default_bindings("k");
    for (size_t i = 0; i < bindings.size(); ++i)
        if (bindings[i].channel == "k." + name) return i;
    throw std::runtime_error("no key " + name);
}

}  // namespace

TEST_CASE("grip decides whose buttons they are") {
    Cockpit c = hotas();
    std::array<HandFrame, 2> hands{idle(), idle()};
    c.update(hands, kDt);

    // Free hand: the trigger works AnyCockpit, the joystick does not see it.
    hands[1].aim = aim_at(c, "button1", 0);
    c.update(hands, kDt);
    CHECK(c.pointer(1).ray);
    CHECK(c.hidden_from_game(1));
    CHECK(c.channels()["button1.press"].value == 0);
    hands[1].state.trigger = 1;
    c.update(hands, kDt);
    CHECK(c.channels()["button1.press"].value == 1);
    CHECK(c.channels()["stick.trigger"].value == 0);
    hands[1].state.trigger = 0;
    c.update(hands, kDt);
    CHECK(c.channels()["button1.press"].value == 0);

    // A trigger pulled before the grab is not a joystick button until it is pulled again.
    hands[1] = at_grip(c, "stick", 0);
    hands[1].aim = aim_at(c, "button1", 0);
    hands[1].fingertip = {0, 3, 0};
    hands[1].state.lower = true;
    c.update(hands, kDt);
    hands[1].grip = 1;
    c.update(hands, kDt);
    REQUIRE(c.held_by(1) >= 0);
    c.update(hands, kDt);
    CHECK(c.channels()["stick.lower"].value == 0);
    hands[1].state.lower = false;
    c.update(hands, kDt);
    hands[1].state.lower = true;
    c.update(hands, kDt);
    CHECK(c.channels()["stick.lower"].value == 1);

    // Held: the trigger belongs to the joystick although the hand points at a button.
    hands[1].state.trigger = 1;
    c.update(hands, kDt);
    CHECK(c.channels()["stick.trigger"].value == 1);
    CHECK(c.channels()["button1.press"].value == 0);

    // Letting go with the trigger still pulled clicks nothing.
    hands[1].grip = 0;
    c.update(hands, kDt);
    c.update(hands, kDt);
    CHECK(c.channels()["stick.trigger"].value == 0);
    CHECK(c.channels()["button1.press"].value == 0);

    // A hand pointing at nothing leaves its buttons to the game.
    hands[1] = idle();
    hands[1].state.trigger = 1;
    for (int i = 0; i < 60; ++i) c.update(hands, kDt);
    CHECK_FALSE(c.hidden_from_game(1));
}

TEST_CASE("finger press, slide and release") {
    Cockpit c = hotas();
    std::array<HandFrame, 2> hands{idle(), idle()};
    const size_t g = key(c, "G"), h = key(c, "H");
    const auto move = [&](size_t k, float height) {
        hands[0].fingertip = above(c, "keyboard", k, height);
        c.update(hands, kDt);
        const Channels ch = c.channels();
        return std::pair{ch.at("keyboard.G").value, ch.at("keyboard.H").value};
    };
    CHECK(move(g, 0.03f) == std::pair{0.0f, 0.0f});
    CHECK(c.hidden_from_game(0));
    CHECK(move(g, -0.004f) == std::pair{1.0f, 0.0f});
    CHECK(c.take_haptic(0).strength > 0);
    CHECK(move(g, 0.001f) == std::pair{1.0f, 0.0f});   // hysteresis
    CHECK(move(g, -0.004f) == std::pair{1.0f, 0.0f});
    CHECK(move(h, -0.004f) == std::pair{0.0f, 0.0f});  // sliding sideways presses nothing new
    CHECK(move(h, 0.01f) == std::pair{0.0f, 0.0f});
    CHECK(move(h, -0.004f) == std::pair{0.0f, 1.0f});
    hands[0].valid = false;  // tracking lost: no stuck key
    c.update(hands, kDt);
    CHECK(c.channels()["keyboard.H"].value == 0);
    hands[0].valid = true;
    CHECK(move(g, -0.02f) == std::pair{0.0f, 0.0f});  // appeared below the surface
    CHECK(move(g, 0.01f) == std::pair{0.0f, 0.0f});   // and came up through it
}

TEST_CASE("a quick finger, also one that comes down between two keys, presses the nearer") {
    const auto tap = [](float across, float aside) {  // from G towards H, one frame above and the next below
        Cockpit c = hotas();
        std::array<HandFrame, 2> hands{idle(), idle()};
        const Vec3 g = above(c, "keyboard", key(c, "G"), 0), h = above(c, "keyboard", key(c, "H"), 0);
        const Vec3 up = above(c, "keyboard", key(c, "G"), 0.012f) - g, at = g + (h - g) * across;
        hands[0].fingertip = at + up;
        c.update(hands, kDt);
        hands[0].fingertip = at - up + (h - g) * aside;  // it slides on while it is below
        c.update(hands, kDt);
        const Channels ch = c.channels();
        return std::pair{ch.at("keyboard.G").value, ch.at("keyboard.H").value};
    };
    CHECK(tap(0, 0) == std::pair{1.0f, 0.0f});
    for (const float across : {0.46f, 0.48f, 0.5f, 0.52f, 0.54f}) {
        const auto [g, h] = tap(across, 0);
        CHECK(g + h == 1);
    }
    CHECK(tap(0.3f, 0.3f) == std::pair{1.0f, 0.0f});  // it went through G
}

TEST_CASE("a tap lasts long enough for a slow game") {
    Taps taps;
    const auto frame = [&](float key, float axis) {
        OutputState s{{"key", {{"G", key}, {"Home, End", key}}}, {"vjoy", {{"1:axis:X", axis}}}};
        taps.hold(s, 0.014f);
        return s;
    };
    CHECK(frame(0, 0).at("key").at("G") == 0);
    CHECK(frame(1, 1).at("key").at("G") == 1);
    int more = 0;
    while (frame(0, 0).at("key").at("G") == 1) ++more;
    CHECK(more >= 3);
    CHECK(more <= 5);
    frame(1, 1);
    const OutputState after = frame(0, 0);
    CHECK(after.at("key").at("Home, End") == 0);
    CHECK(after.at("vjoy").at("1:axis:X") == 0);
    for (int n = 0; n < 20; ++n) frame(1, 0);
    CHECK(frame(0, 0).at("key").at("G") == 0);  // a long press ends at once
}

TEST_CASE("keyboard modifiers latch for one key") {
    auto k = make_control("keyboard", read_json(kRoot / "assets/controls/keyboard_basic/control.json"));
    const auto names = k->default_bindings("k");
    const auto index = [&](const std::string& n) {
        for (size_t i = 0; i < names.size(); ++i)
            if (names[i].channel == "k." + n) return static_cast<int>(i);
        throw std::runtime_error(n);
    };
    const auto down = [&](const char* n) {
        Channels ch;
        k->publish("k", ch);
        return ch.at(std::string("k.") + n).value > 0;
    };
    const int shift = index("LShift"), a = index("A");
    k->press(shift);
    k->unpress(shift);
    CHECK(down("LShift"));
    k->press(a);
    CHECK((down("LShift") && down("A")));
    k->unpress(a);
    CHECK_FALSE(down("LShift"));
    k->press(shift);
    k->unpress(shift);
    k->press(shift);
    k->unpress(shift);
    CHECK_FALSE(down("LShift"));  // second tap cancels
    k->press(shift);  // held with one hand while the other types
    k->press(a);
    k->unpress(a);
    CHECK(down("LShift"));
    k->unpress(shift);
    CHECK_FALSE(down("LShift"));
}

TEST_CASE("rotary switch: turned by the wrist, pressed with the trigger, a finger or the ray") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto value = [](const IControl& c, const std::string& name) {
        Channels ch;
        c.publish("s", ch);
        return ch.at("s." + name).value;
    };
    auto params = types.at("selector_dial").params;
    params["positions"] = 3;
    params["step_deg"] = 20;
    auto dial = make_control("rotary", params);
    HandState h;
    const Pose start = rotation({1, 0, 0}, -50) * rotation({0, 0, 1}, 20);  // the hand need not be square to the knob
    const auto turn = [&](IControl& c, float degrees) {  // clockwise as seen from above
        h.palm = rotation({0, 1, 0}, -degrees) * start;
        c.hold(h);
        return c.take_haptic().strength;
    };
    CHECK(value(*dial, "pos_1") == 1);
    h.palm = start;
    h.trigger = 1;  // still down from before
    dial->grab(h);
    turn(*dial, 0);
    CHECK(value(*dial, "press") == 0);
    h.trigger = 0;
    CHECK(turn(*dial, 11) == 0);
    CHECK(value(*dial, "pos_1") == 1);
    CHECK(turn(*dial, 13) == haptic::kNotch.strength);
    CHECK((value(*dial, "pos_1") == 0 && value(*dial, "pos_2") == 1));
    CHECK(turn(*dial, 11) == 0);  // trembling at the edge
    CHECK(value(*dial, "pos_2") == 1);
    dial->tick(0.01f);
    CHECK(value(*dial, "next") == 1);
    dial->tick(0.1f);
    CHECK(value(*dial, "next") == 0);
    h.trigger = 1;
    turn(*dial, 40);  // pulling the trigger does not turn it
    CHECK((value(*dial, "press") == 1 && value(*dial, "press_2") == 1 && value(*dial, "press_1") == 0));
    h.trigger = 0;
    turn(*dial, 40);
    CHECK((value(*dial, "press") == 0 && value(*dial, "pos_2") == 1));
    int stops = 0;
    for (float a = 40; a < 160; a += 2) stops += turn(*dial, a) == haptic::kStop.strength;
    CHECK(stops == 1);
    CHECK(value(*dial, "pos_3") == 1);
    turn(*dial, 130);  // back from the stop without having to undo the way beyond it
    CHECK(value(*dial, "pos_2") == 1);
    dial->release(1);

    const auto touch = [&](float depth) {
        dial->press(0);
        dial->sink(0, 0);
        dial->sink(0, depth);
        CHECK(value(*dial, "press") == (depth > 0.5f ? 1 : 0));
        dial->unpress(0);
        const bool pressed = value(*dial, "press_2") == 1;
        dial->tick(0.2f);
        CHECK(value(*dial, "press") == 0);
        return pressed;
    };
    CHECK(touch(0.006f));
    CHECK_FALSE(touch(0.05f));  // the hand went on to take hold of it
    CHECK_FALSE(touch(1));  // the ray has pressed it already

    auto knob = make_control("rotary", types.at("knob_round").params);
    h.palm = start;
    knob->grab(h);
    for (float a = 0; a <= 400; a += 5) turn(*knob, a);  // more than a full turn
    int sent = 0;
    for (int i = 0; i < 200; ++i) {
        const float before = value(*knob, "next");
        knob->tick(0.01f);
        sent += before == 0 && value(*knob, "next") == 1;
    }
    CHECK(sent == 4);  // one after another, but it does not run on for long
    CHECK((value(*knob, "pos_1") == 0 && value(*knob, "previous") == 0));
    for (float a = 400; a >= 380; a -= 5) turn(*knob, a);
    knob->tick(0.01f);
    CHECK(value(*knob, "previous") == 1);
    params["turn"] = "both";
    CHECK_THROWS(make_control("rotary", params));
}

TEST_CASE("the lever of a switch is taken with the trigger and follows the hand") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const nlohmann::json none = nlohmann::json::object();
    Profile p;
    p.controls = {{"g", "grid_panel", translation({0, -0.4f, -0.5f}) * rotation({1, 0, 0}, 60), none},
                  {"two", "toggle", {}, none, "g", {0, 0}},
                  {"three", "toggle", {}, {{"positions", 3}, {"pulse", true}}, "g", {1, 0}},
                  {"spring", "toggle", {}, {{"positions", 3}, {"spring", true}}, "g", {2, 0}}};
    arrange(p, types);
    Cockpit c(p, types);
    std::array<HandFrame, 2> hands{idle(), idle()};
    std::map<std::string, int> seen;  // how often each signal came on
    std::map<std::string, float> last;
    const auto step = [&](int frames = 1) {
        for (; frames > 0; --frames) {
            c.update(hands, kDt);
            for (const auto& [name, ch] : c.channels()) {
                if (ch.value > 0 && last[name] <= 0) ++seen[name];
                last[name] = ch.value;
            }
        }
    };
    const auto on = [&](const std::string& name) { return c.channels().at(name).value > 0; };
    const auto move = [&](const std::string& id, float up, int frames) {  // along the panel
        const Vec3 by = c.world(find(c, id)).rotate({0, 0, -up});
        for (int n = 0; n < frames; ++n) {
            hands[1].state.palm.p = hands[1].state.palm.p + by * (1.0f / static_cast<float>(frames));
            hands[1].fingertip = hands[1].fingertip + by * (1.0f / static_cast<float>(frames));
            step();
        }
    };
    const auto take = [&](const std::string& id) {
        hands[1].state.trigger = 0;
        hands[1].fingertip = c.world(find(c, id)).apply({0, 0.05f, 0.01f});  // near it, not on it
        step(2);
        CHECK(find(c, id).reachable);
        hands[1].state.trigger = 1;
        step();
        CHECK(&c.instances()[c.pinched_by(1)] == &find(c, id));
        seen.clear();
    };
    const auto let_go = [&] {
        hands[1].state.trigger = 0;
        step(20);
        CHECK(c.pinched_by(1) == -1);
    };

    take("two");
    step(30);
    CHECK_FALSE(on("two.up"));  // taking it does not flip it
    hands[1].fingertip.z -= 0.02f;  // neither does the finger that pulls the trigger further
    step(5);
    CHECK_FALSE(on("two.up"));
    hands[1].fingertip.z += 0.02f;
    move("two", 0.012f, 5);
    CHECK(on("two.up"));
    step(20);  // each flip is a press of its own
    move("two", 0.05f, 5);  // far beyond the end: on the way back it answers at once
    move("two", -0.012f, 5);
    CHECK_FALSE(on("two.up"));
    step(20);
    move("two", 0.012f, 5);
    let_go();
    CHECK(on("two.up"));
    CHECK(seen["two.flip"] == 3);

    take("three");
    move("three", 0.012f, 5);
    CHECK(seen["three.up"] == 1);
    step(20);
    move("three", -0.03f, 6);  // through the middle to the other end
    step(20);
    CHECK((seen["three.down"] == 1 && seen["three.middle"] == 0));
    move("three", 0.013f, 5);  // and it can be put there
    step(20);
    let_go();
    CHECK((seen["three.middle"] == 1 && seen["three.up"] == 1));

    take("spring");
    move("spring", 0.013f, 5);
    step(30);
    CHECK((on("spring.up") && seen["spring.up"] == 1));  // for as long as it is held
    let_go();
    CHECK((!on("spring.up") && !on("spring.down")));

    // Lost tracking lets go, and with a grip closed on it by the way nothing else is taken.
    take("spring");
    hands[1].grip = 1;
    move("spring", -0.013f, 5);
    CHECK((on("spring.down") && c.held_by(1) == -1));
    hands[1].valid = false;
    step(20);
    CHECK((c.pinched_by(1) == -1 && !on("spring.down")));
}

TEST_CASE("switches and latching buttons") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto value = [](const IControl& c, const char* name) {
        Channels ch;
        c.publish("s", ch);
        return ch.at(std::string("s.") + name).value;
    };
    auto params = types.at("toggle").params;
    auto two = make_control("switch", params);
    CHECK(value(*two, "up") == 0);
    two->press(0);
    CHECK(value(*two, "up") == 1);
    CHECK(value(*two, "flip") == 1);
    two->tick(0.2f);
    CHECK(value(*two, "flip") == 0);
    params["positions"] = 3;
    auto three = make_control("switch", params);
    REQUIRE(three->pads().size() == 2);
    CHECK((value(*three, "up") == 0 && value(*three, "down") == 0));
    three->press(1);
    CHECK(value(*three, "down") == 1);
    three->press(0);
    CHECK(value(*three, "middle") == 1);
    three->press(0);
    CHECK((value(*three, "up") == 1 && value(*three, "middle") == 0));
    params["pulse"] = true;
    auto pulse = make_control("switch", params);
    CHECK(value(*pulse, "middle") == 0);  // nothing is sent before it is touched
    pulse->press(0);
    CHECK(value(*pulse, "up") == 1);
    pulse->tick(0.2f);
    CHECK(value(*pulse, "up") == 0);
    pulse->press(1);
    CHECK((value(*pulse, "middle") == 1 && value(*pulse, "up") == 0));
    params = types.at("toggle").params;
    params["spring"] = true;
    auto spring = make_control("switch", params);
    REQUIRE(spring->pads().size() == 2);
    for (int i = 0; i < 2; ++i) {  // every push counts, it never stays up
        spring->press(0);
        spring->tick(0.5f);
        CHECK((value(*spring, "up") == 1 && value(*spring, "down") == 0));  // for as long as it is held
        spring->unpress(0);
        spring->tick(0.01f);
        CHECK((value(*spring, "up") == 0 && value(*spring, "down") == 0));
    }
    spring->press(1);
    spring->unpress(1);
    CHECK(value(*spring, "down") == 1);  // a quick tap is still long enough for the game
    spring->tick(0.2f);
    CHECK(value(*spring, "down") == 0);
    params = types.at("button_round").params;
    params["latching"] = true;
    auto button = make_control("button", params);
    button->press(0);
    button->unpress(0);
    CHECK(value(*button, "press") == 1);
    button->press(0);
    button->unpress(0);
    CHECK(value(*button, "press") == 0);
}

TEST_CASE("a switch under a cover: opened first, then flipped; closed it goes back") {
    auto params = load_control_types(kRoot / "assets/controls").at("toggle").params;
    CHECK(make_control("switch", params)->hidden("cover"));
    params["cover"] = true;
    for (const bool closes : {false, true})
        for (const int positions : {2, 3}) {
            params["positions"] = positions;
            params["cover_closes"] = closes;
            const auto c = make_control("switch", params);
            const auto value = [&](const char* name) {
                Channels ch;
                c->publish("s", ch);
                return ch.at(std::string("s.") + name).value;
            };
            const auto wait = [&](float seconds) {
                for (float t = 0; t < seconds; t += 0.02f) c->tick(0.02f);
            };
            const auto tap = [&](size_t pad) { c->press(static_cast<int>(pad)), c->unpress(static_cast<int>(pad)); };
            CHECK_FALSE(c->hidden("cover"));
            REQUIRE(c->pads().size() == 1);
            const float lid = c->pads()[0].center.y;
            tap(0);
            CHECK((value("cover") == 1 && value("up") == 0 && value("flip") == 0));
            CHECK(c->pads()[0].center.y < lid);
            wait(1);
            tap(0);
            CHECK(value("up") == 1);
            wait(10);
            CHECK((value("cover") == 1 && value("up") == 1));  // stays open while it is on
            tap(c->pads().size() - 2);
            CHECK(value("up") == 0);
            CHECK(value("cover") == 1);
            wait(3);
            CHECK(value("cover") == (closes ? 0 : 1));
            if (closes) continue;

            tap(0);
            wait(1);
            CHECK(value("up") == 1);
            tap(c->pads().size() - 1);  // the raised lid: closes and puts the switch back
            CHECK((value("cover") == 0 && value("up") == 0 && value("flip") == 1));
        }
}

TEST_CASE("the cover on a tilted panel: with a finger, the ray and the trigger") {
    for (const float tilt : {0.0f, 55.0f, 72.0f}) {
        CAPTURE(tilt);
        Profile p;
        p.controls = {{"s", "toggle", translation({0.2f, -0.1f, -0.5f}) * rotation({0, 1, 0}, 30) * rotation({1, 0, 0}, tilt), {{"cover", true}}}};
        Cockpit c(p, load_control_types(kRoot / "assets/controls"));
        c.seat({});
        std::array<HandFrame, 2> hands;
        HandFrame& h = hands[1];
        const auto world = [&](Vec3 v) { return c.world(c.instances()[0]).apply(v); };
        const auto put = [&](Vec3 at) {  // the hand as it is when it reaches for the panel, its ray going into it
            h.valid = true;
            h.state.palm = h.aim = c.world(c.instances()[0]) * translation(at) * rotation({1, 0, 0}, -90);
            h.fingertip = world(at);
            c.update(hands, 1 / 72.0f);
        };
        const auto away = [&] {
            h.state.trigger = 0;
            for (int i = 0; i < 30; ++i) put({0, 0.6f, 0.5f});
        };
        const auto value = [&](const char* name) { return c.channels().at(std::string("s.") + name).value; };
        const auto poke = [&](Vec3 at) {
            for (const float y : {0.05f, 0.03f, 0.01f, -0.004f, 0.02f, 0.05f}) put(at + Vec3{0, y, 0});
            away();
        };
        const auto shoot = [&](Vec3 at) {
            for (const float pull : {0.0f, 0.0f, 1.0f, 1.0f, 0.0f}) h.state.trigger = pull, put(at + Vec3{0, 0.25f, 0});
            away();
        };
        const auto turn = [&](std::vector<Vec3> way) {
            const Vec3 beside{0, 0, way.front().z > 0 ? 0.04f : -0.04f};  // comes from the side, or the finger would press it on its way
            for (const float far : {1.0f, 0.5f, 0.1f}) put(way.front() + beside * far);
            for (const float pull : {0.0f, 0.0f, 1.0f}) h.state.trigger = pull, put(way.front());
            for (size_t n = 1; n < way.size(); ++n)
                for (int i = 1; i <= 10; ++i) put(way[n - 1] + (way[n] - way[n - 1]) * (static_cast<float>(i) / 10));
            away();
        };
        const auto lid = [&] { return c.instances()[0].control->pads().back().center; };
        away();
        for (const auto& press : std::vector<std::function<void(Vec3)>>{poke, shoot}) {
            press(lid());
            CHECK(value("cover") == 1);
            press(c.instances()[0].control->pads()[0].center);
            CHECK(value("up") == 1);
            press(lid());
            CHECK((value("cover") == 0 && value("up") == 0));
        }
        const std::vector<Vec3> open{{0, 0.037f, 0.022f}, {0, 0.065f, 0.005f}, {0, 0.066f, -0.025f}, {0, 0.057f, -0.048f}};
        turn(open);
        CHECK((value("cover") == 1 && value("up") == 0));
        turn({open.rbegin(), open.rend()});
        CHECK(value("cover") == 0);
        turn({open[0], open[0] + (open[1] - open[0]) * 0.5f});  // not far enough: falls back
        CHECK(value("cover") == 0);
        turn({open[0]});  // only a pull of the trigger
        CHECK(value("cover") == 1);
        const Vec3 lever = c.instances()[0].control->pinch().center;
        turn({lever, lever + Vec3{0, 0, -0.03f}});
        CHECK((value("cover") == 1 && value("up") == 1));
        turn({open[3]});
        CHECK((value("cover") == 0 && value("up") == 0));
    }
}

TEST_CASE("the landing gear lever: taken with the whole hand, with the trigger or pushed with a finger") {
    Profile p;
    p.controls = {{"gear", "gear_lever", translation({0.1f, -0.4f, -0.4f}), nlohmann::json::object()}};
    Cockpit c(p, load_control_types(kRoot / "assets/controls"));
    const auto& i = find(c, "gear");
    std::array<HandFrame, 2> hands{};
    const auto on = [&](const char* name) { return c.channels().at(std::string("gear.") + name).value == 1; };
    const auto put = [&](Vec3 at) { hands[1].valid = true, hands[1].state.palm = hands[1].aim = translation(at), hands[1].fingertip = at; };
    const auto pull = [&](bool whole, float by) {
        const Vec3 from = c.world(i).apply(i.control->grip().center);
        put(from);
        const auto close = [&](float v) { (whole ? hands[1].grip : hands[1].state.trigger) = v, c.update(hands, kDt); };
        close(0);
        close(1);
        CHECK((c.held_by(1) == 0) == whole);
        CHECK((c.pinched_by(1) == 0) == !whole);
        for (int n = 1; n <= 20; ++n) put(from + Vec3{0, 0, by * static_cast<float>(n) / 20}), c.update(hands, kDt);
        close(0);
        put({0, 5, 0});
        for (int n = 0; n < 20; ++n) c.update(hands, kDt);
    };
    put({0, 5, 0});
    c.update(hands, kDt);
    CHECK((on("down") && !on("up")));  // it stands on its wheels
    for (const bool whole : {true, false}) {
        pull(whole, -0.02f);
        CHECK(on("down"));  // a touch is not enough
        pull(whole, -0.07f);
        CHECK((on("up") && !on("down")));
        pull(whole, 0.07f);
        CHECK(on("down"));
    }
}

TEST_CASE("slider: touched, taken, steps, the middle") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto level = [](const IControl& c) {
        Channels ch;
        c.publish("s", ch);
        CHECK(ch.at("s.level").kind == ChannelKind::Slider);
        return ch.at("s.level").value;
    };
    auto params = types.at("slider_panel").params;
    const Vec3 start = vec3(params["start"]), travel = vec3(params["travel"]);
    auto c = make_control("slider", params);
    CHECK(level(*c) == 0);
    c->press(0);
    c->drag(0, start + travel * 0.6f);
    CHECK(level(*c) == Approx(0.6f));
    c->drag(0, start + travel * 1.2f);
    CHECK(level(*c) == 1);
    CHECK(c->take_haptic().strength == haptic::kStop.strength);
    c->drag(0, start + travel * 0.7f);
    c->unpress(0);
    CHECK(level(*c) == Approx(0.7f));  // stays
    CHECK(length(c->pinch().center - (start + travel * 0.7f)) < 1e-5f);  // is taken where it stands
    c->pinched({});
    CHECK(level(*c) == Approx(0.7f));  // and does not jump
    c->pinched(travel * 0.2f);
    CHECK(level(*c) == Approx(0.9f));
    c->pinched(travel * 0.8f);
    c->pinched(travel * 0.7f);  // beyond the end: on the way back it answers at once
    CHECK(level(*c) == Approx(0.9f));
    c->unpinch();
    CHECK(level(*c) == Approx(0.9f));

    params["steps"] = 3;
    c = make_control("slider", params);
    c->pinched({});
    c->pinched(travel * 0.4f);
    CHECK(level(*c) == Approx(1 / 3.0f));
    CHECK(c->take_haptic().strength == haptic::kNotch.strength);
    c->pinched(travel * 0.45f);
    CHECK(c->take_haptic().strength == 0);

    params["steps"] = 0;
    params["middle"] = true;
    c = make_control("slider", params);
    CHECK(level(*c) == 0.5f);
    c->press(0);
    c->drag(0, start + travel * 0.53f);
    CHECK(level(*c) == 0.5f);
    c->drag(0, start + travel * 0.6f);
    c->unpress(0);
    CHECK(level(*c) == Approx(0.6f));

    params["spring"] = true;
    c = make_control("slider", params);
    c->press(0);
    c->drag(0, start);
    CHECK(level(*c) == 0);
    c->unpress(0);
    CHECK(level(*c) == 0.5f);

    params["steps"] = 11;
    CHECK_THROWS(make_control("slider", params));
}

TEST_CASE("slider: a finger in the cockpit moves it and feels it") {
    const auto types = load_control_types(kRoot / "assets/controls");
    Profile p;
    p.controls = {{"trim", "slider_panel", translation({0, -0.3f, -0.4f})}};
    Cockpit c(p, types);
    const Vec3 start = vec3(types.at("slider_panel").params["start"]);
    std::array<HandFrame, 2> hands;
    HandFrame& f = hands[1];
    f.valid = true;
    f.state.palm = translation({0, 5, 0});
    f.aim = translation({0, 5, 0}) * rotation({1, 0, 0}, 90);
    const auto finger = [&](float along, float height) {
        f.fingertip = Vec3{0, -0.3f + start.y + height, -0.4f + start.z - along};
        c.update(hands, kDt);
    };
    finger(0.01f, 0.02f);
    finger(0.01f, -0.002f);
    c.take_haptic(1);
    float strongest = 0;
    for (int i = 0; i < 40; ++i) {
        finger(0.01f + 0.001f * static_cast<float>(i), -0.002f);
        strongest = std::max(strongest, c.take_haptic(1).strength);
    }
    CHECK(c.channels().at("trim.level").value == Approx(0.049f / 0.076f).epsilon(0.01));
    CHECK(strongest > 0);
    finger(0.049f, 0.03f);
    CHECK(c.pointer(1).pressed == false);
    CHECK(c.channels().at("trim.level").value == Approx(0.049f / 0.076f).epsilon(0.01));
}

TEST_CASE("size: what is pressed changes as a whole, with the panel it stands on") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const json panel = {{"version", 1}, {"name", "x"}, {"bindings", json::array()}, {"controls", {
        {{"id", "g"}, {"type", "grid_panel"}, {"position", {0, -0.3, -0.5}}, {"rotation", {30, 40, 0}}, {"params", {{"columns", 4}, {"rows", 2}, {"size", 0.7}}}},
        {{"id", "b"}, {"type", "button_round"}, {"position", {0, 0, 0}}, {"panel", "g"}, {"slot", {3, 1}}},
        {{"id", "s"}, {"type", "slider_panel"}, {"position", {0, 0, 0}}, {"panel", "g"}, {"slot", {0, 0}}, {"params", {{"size", 1.3}}}}}}};
    Cockpit c(parse_profile(panel, types), types);
    const auto& g = find(c, "g");
    const auto& b = find(c, "b");
    CHECK(b.whole == Approx(0.7f));
    CHECK(find(c, "s").whole == Approx(0.7f));  // not its own
    CHECK(length(b.pose.p - g.pose.p) == Approx(length((g.pose * Grid{4, 2}.place({3, 1}, b.type.cells)).p - g.pose.p) * 0.7f).epsilon(0.01));
    // A finger presses it where it is seen, and lets go 3 mm above it.
    const Vec3 top = b.control->pads()[0].center;
    std::array<HandFrame, 2> hands;
    hands[1].valid = true;
    hands[1].state.palm = translation({0, 5, 0});
    hands[1].aim = translation({0, 5, 0}) * rotation({1, 0, 0}, 90);
    const auto finger = [&](float height) {
        hands[1].fingertip = c.world(find(c, "b")).apply(top + Vec3{0, height, 0});
        c.update(hands, kDt);
        return c.channels().at("b.press").value;
    };
    CHECK(finger(0.02f) == 0);
    CHECK(finger(-0.002f) == 1);
    CHECK(finger(0.02f) == 0);

    auto wrong = panel;
    wrong["controls"][0]["params"]["size"] = 2.2;
    CHECK_THROWS(Cockpit(parse_profile(wrong, types), types));
}

TEST_CASE("size: a held control keeps its handle, and the hand its size") {
    const auto types = load_control_types(kRoot / "assets/controls");
    for (const char* type : {"stick_basic", "stick_center", "throttle_basic", "throttle_flat", "throttle_twin", "collective_basic", "mode_lever", "mode_lever_flat", "wheel_basic", "wheel_formula", "handlebar_basic", "handlebar_sport", "yoke_basic", "shifter_basic", "handbrake_basic", "gear_lever", "pull_handle", "knob_round", "selector_dial"}) {
        for (const float size : {0.6f, 1.3f}) {
            CAPTURE(type);
            CAPTURE(size);
            Profile p;
            p.controls = {{"c", type, translation({0.1f, -0.4f, -0.4f}), {{"size", size}}}};
            Cockpit c(p, types);
            const auto& i = find(c, "c");
            const auto& given = types.at(type).params;
            CHECK((i.whole == 1) == (given.contains("head") && !given["head"].contains("apart")));
            std::array<HandFrame, 2> hands{};
            const auto at = [&](float grip, Vec3 by) {
                HandFrame f;
                f.valid = true;
                f.grip = grip;
                f.state.palm = translation(c.world(i).apply(i.control->grip().center) + by) * rotation({1, 0, 0}, -30);
                return f;
            };
            hands[1] = at(0, {});
            c.update(hands, kDt);
            const HandFrame held = hands[1] = at(1, {});
            c.update(hands, kDt);
            REQUIRE(c.held_by(1) == 0);
            const Pose shown = c.shown_palm(1);
            CHECK(length(shown.rotate({1, 0, 0})) == Approx(1).epsilon(0.001));
            CHECK(length(shown.p - held.state.palm.p) < 0.12f);
        }
    }
    // A short throttle: the hand goes a shorter way for the whole axis.
    Profile p;
    p.controls = {{"t", "throttle_basic", {}, {{"size", 0.6}, {"mode", "one-sided"}, {"middle_zone", 0}}}};
    Cockpit c(p, types);
    std::array<HandFrame, 2> hands{};
    hands[1] = at_grip(c, "t", 0);
    c.update(hands, kDt);
    hands[1] = at_grip(c, "t", 1);
    c.update(hands, kDt);
    hands[1].state.palm.p.z -= 0.16f * 0.6f * 0.5f;
    c.update(hands, kDt);
    CHECK(c.channels().at("t.value").value == Approx(0.5f).epsilon(0.02));
}

TEST_CASE("the base of a throttle: longer with a longer way, lower with the handle on it") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto grip = [&](const std::string& type, const nlohmann::json& params) {
        Profile p;
        p.controls = {{"t", type, {}, params}};
        Cockpit c(p, types);
        return find(c, "t").control->grip().center;
    };
    for (const std::string type : {"throttle_basic", "throttle_flat", "throttle_twin", "mode_lever", "stick_basic", "stick_center", "collective_basic"}) {
        CAPTURE(type);
        const float lower = grip(type, nlohmann::json::object()).y - grip(type, {{"base_height", 0.1}}).y;
        CHECK(lower > 0.02f);
        CHECK(lower < 0.09f);
        CHECK_THROWS(grip(type, {{"base_height", 0}}));
    }
    Profile p;
    p.controls = {{"t", "throttle_basic", {}, {{"base_length", 1.5}, {"base_height", 0.1}, {"mode", "one-sided"}, {"middle_zone", 0}}}};
    Cockpit c(p, types);
    std::array<HandFrame, 2> hands{};
    hands[1] = at_grip(c, "t", 0);
    c.update(hands, kDt);
    hands[1] = at_grip(c, "t", 1);
    c.update(hands, kDt);
    hands[1].state.palm.p.z -= 0.16f * 1.5f * 0.5f;
    c.update(hands, kDt);
    CHECK(c.channels().at("t.value").value == Approx(0.5f).epsilon(0.02));
}

TEST_CASE("half of a channel") {
    Channels ch;
    const auto run = [&](float throttle, float twist) {
        ch["t"] = {ChannelKind::Slider, throttle};
        ch["w"] = {ChannelKind::Axis, twist};
        return route({{"t", "xbox:1:axis:RT", false, 1}, {"t", "xbox:1:axis:LT", false, -1},
                      {"w", "xbox:1:button:RB", false, 1}, {"w", "xbox:1:button:LB", false, -1}}, ch)["xbox"];
    };
    auto s = run(0.5f, 0);
    CHECK(s["1:axis:RT"] == -1);  // triggers released, nothing pressed
    CHECK(s["1:axis:LT"] == -1);
    CHECK(s["1:button:RB"] == 0);
    CHECK(s["1:button:LB"] == 0);
    s = run(1, -0.6f);
    CHECK(s["1:axis:RT"] == 1);
    CHECK(s["1:axis:LT"] == -1);
    CHECK(s["1:button:LB"] == 1);
    CHECK(s["1:button:RB"] == 0);
    CHECK(run(0.25f, 0)["1:axis:LT"] == 0);
}

TEST_CASE("Ace Combat 8: both triggers for a high-G turn, both stick clicks for flares") {
    const Profile p = parse_profile(read_json(kRoot / "examples/Ace-Combat-8/AC8.json"));
    const Cockpit c(p, load_control_types(kRoot / "assets/controls"));
    Channels ch = c.channels();
    const auto pad = [&] { return route(c.bindings(p), ch).at("xbox"); };
    CHECK(pad().at("1:axis:LT") == -1);  // the lever stands in the middle: cruising
    CHECK(pad().at("1:axis:RT") == -1);
    ch["throttle.value"].value = 1;
    CHECK(pad().at("1:axis:RT") == 1);
    CHECK(pad().at("1:axis:LT") == -1);
    ch["throttle.trigger"].value = 1;
    CHECK(pad().at("1:axis:LT") == 1);
    CHECK(pad().at("1:axis:RT") == 1);
    ch["throttle.value"].value = 0.5f;
    CHECK(pad().at("1:axis:LT") == 1);
    CHECK(pad().at("1:axis:RT") == 1);
    ch["throttle.upper"].value = 1;
    CHECK(pad().at("1:button:LS") == 1);
    CHECK(pad().at("1:button:RS") == 1);
    ch["stick.y"].value = 1;  // pulled: the thumbstick down, nose up
    CHECK(pad().at("1:axis:LY") == -1);
}

TEST_CASE("key names") {
    CHECK(parse_keys("g") == std::vector<Key>{{0x22}});
    CHECK(parse_keys("RCtrl+F10+0") == std::vector<Key>{{0x1D, true}, {0x44}, {0x0B}});
    CHECK_FALSE(parse_keys("LCtrl+"));
    CHECK_FALSE(parse_keys("banana"));
}

TEST_CASE("a binding that depends on another control") {
    const auto file = nlohmann::json::parse(R"({"version": 1, "name": "x", "controls": [], "bindings": [
        {"channel": "step.up", "target": "key:H", "when": "kind.pos_1"},
        {"channel": "step.up", "target": "key:Y", "when": "kind.pos_2"},
        {"channel": "step.up", "target": "key:Z", "when": "gone.pos_1"}]})");
    const Profile p = parse_profile(nlohmann::json::parse(to_text(parse_profile(file)), nullptr, true, true));
    REQUIRE(p.bindings.size() == 3);
    CHECK(p.bindings[1].when == "kind.pos_2");
    const auto keys = [&](float step, int kind) {
        const Channels c{{"step.up", {ChannelKind::Button, step}},
                         {"kind.pos_1", {ChannelKind::Button, kind == 1 ? 1.0f : 0.0f}},
                         {"kind.pos_2", {ChannelKind::Button, kind == 2 ? 1.0f : 0.0f}}};
        return route(p.bindings, c).at("key");
    };
    CHECK(keys(1, 1) == std::map<std::string, float>{{"H", 1.0f}, {"Y", 0.0f}, {"Z", 0.0f}});
    CHECK(keys(1, 2) == std::map<std::string, float>{{"H", 0.0f}, {"Y", 1.0f}, {"Z", 0.0f}});
    CHECK(keys(0, 2) == std::map<std::string, float>{{"H", 0.0f}, {"Y", 0.0f}, {"Z", 0.0f}});
}

TEST_CASE("keys in a row") {
    CHECK(parse_steps("LShift+1, 3") == std::vector<std::vector<Key>>{{{0x2A}, {0x02}}, {{0x04}}});
    CHECK_FALSE(parse_steps("Home,"));
    CHECK_FALSE(parse_steps("Home, banana"));

    const std::string a = "Home, PageUp, PageUp", b = "Home, End";
    const Key home{0x47, true}, up{0x49, true}, end{0x4F, true};
    StepPlayer player;
    std::vector<Key> typed;
    const auto run = [&](float at_a, float at_b, int frames) {
        for (int i = 0; i < frames; ++i) {
            const auto before = player.down();
            player.update({{a, at_a}, {b, at_b}}, 0.011f);
            if (player.down() != before && !player.down().empty()) typed.push_back(player.down()[0]);
        }
    };
    run(1, 0, 60);
    CHECK(typed.empty());  // the switch stood there when the profile was loaded
    run(0, 0, 5);
    run(1, 0, 90);  // held: typed once
    CHECK(typed == std::vector<Key>{home, up, up});
    CHECK(player.down().empty());

    typed.clear();
    run(0, 0, 5);
    run(1, 0, 3);
    run(0, 1, 90);  // turned on past the first mark
    CHECK(typed == std::vector<Key>{home, home, end});

    typed.clear();
    run(0, 0, 5);
    run(1, 0, 3);
    run(0, 0, 3);  // a short press still types all of it
    run(0, 1, 90);
    CHECK(typed == std::vector<Key>{home, up, up, home, end});

    run(1, 0, 2);
    player.reset();
    CHECK(player.down().empty());
}

TEST_CASE("holding a control hides both controllers from the game") {
    Cockpit c = hotas();
    std::array<HandFrame, 2> hands{idle(), idle()};
    c.update(hands, kDt);
    CHECK_FALSE(c.hidden_from_game(0));
    CHECK_FALSE(c.hidden_from_game(1));
    hands[1] = at_grip(c, "stick", 0);
    hands[1].fingertip = {0, 3, 0};
    c.update(hands, kDt);
    CHECK(c.hidden_from_game(1));  // before the grip closes, so that the squeeze itself is not seen
    CHECK_FALSE(c.hidden_from_game(0));
    hands[1].grip = 1;
    c.update(hands, kDt);
    REQUIRE(c.held_by(1) >= 0);
    CHECK(c.hidden_from_game(0));
    hands[1] = idle();
    c.update(hands, kDt);
    CHECK(c.hidden_from_game(1));  // a button may still be down
    for (int i = 0; i < 60; ++i) c.update(hands, kDt);
    CHECK_FALSE(c.hidden_from_game(0));
    CHECK_FALSE(c.hidden_from_game(1));
}

TEST_CASE("the head of the grip copies the controller") {
    for (const char* type : {"stick_basic", "stick_center", "throttle_basic", "collective_basic", "mode_lever"}) {
        CAPTURE(type);
        const auto types = load_control_types(kRoot / "assets/controls");
        const auto c = make_control(types.at(type).behavior, types.at(type).params);
        // Reaching for the grip and the place where the hand is shown must agree.
        CHECK(length(c->grip().center - c->hand_anchor().p) < 0.005f);
        CHECK(c->seats_hand());
        const Vec3 a = c->hand_anchor().apply({0, 0.03f, -0.05f});
        const auto moved = [&](const char* node) { return length(c->part(node).apply(a) - a); };
        HandState h;
        h.palm = translation(c->grip().center);
        c->grab(h);
        for (const char* node : {"trigger_right", "lower_right", "upper_left", "ministick_left", "rest_right"}) {
            CHECK_FALSE(c->lit(node));
            CHECK(moved(node) < 1e-4f);
        }
        h.trigger = h.stick_x = 1;
        h.lower = true;
        c->hold(h);
        CHECK(c->lit("trigger_right"));
        CHECK(c->lit("lower_left"));
        CHECK_FALSE(c->lit("upper_right"));
        CHECK(c->lit("ministick_right"));
        CHECK(moved("lower_right") == doctest::Approx(0.0015f).epsilon(0.01));
        CHECK(moved("trigger_right") > 0.002f);
        CHECK(c->part("ministick_right").rotate(c->hand_anchor().rotate({0, 1, 0})).x > 0.2f + c->hand_anchor().rotate({0, 1, 0}).x);
        c->release();
        CHECK_FALSE(c->lit("trigger_right"));
        CHECK(c->seats_hand());
    }
}

TEST_CASE("every controller has its head, with all buttons for both hands") {
    std::vector<std::string> problems;
    const auto heads = load_heads(kRoot / "assets/heads", problems);
    CHECK(problems.empty());
    REQUIRE(heads.size() >= 5);
    CHECK(heads[0].id == kDefaultHead);
    for (const auto& [controller, id] : std::map<std::string, std::string>{{"oculus_touch", "quest"}, {"pico_controller", "pico"}, {"knuckles", "index"}, {"frame_controller", "frame"},
                                                                          {"playstation_vr2_sense", "psvr2"}, {"psvr2", "psvr2"}, {"something_new", "quest"}, {"", "quest"}})
        CHECK(heads[head_for(heads, controller)].id == id);
    for (const Head& h : heads) {
        CAPTURE(h.id);
        std::ifstream file(h.model, std::ios::binary);
        const std::string model{std::istreambuf_iterator<char>(file), {}};
        for (const char* node : {"handle", "rest", "trigger", "lower", "upper", "ministick"})
            for (const char* side : {"_left", "_right"}) CHECK(model.find("\"" + std::string(node) + side + "\"") != std::string::npos);
    }
    // Models that bring the buttons of the Quest 3 themselves move them by the usual numbers.
    const HeadShape usual, quest = heads[0].shape;
    CHECK(usual.face_deg == quest.face_deg);
    CHECK(length(usual.trigger_pivot - quest.trigger_pivot) + length(usual.stick_pivot - quest.stick_pivot) == Approx(0));
    CHECK(usual.trigger_swing == quest.trigger_swing);
    CHECK_THROWS(parse_head("x", "{}"));
}

TEST_CASE("the head of any controller stands on every held control and moves with it") {
    const auto types = load_control_types(kRoot / "assets/controls");
    std::vector<std::string> problems;
    const auto heads = load_heads(kRoot / "assets/heads", problems);
    int with = 0;
    for (const auto& [name, type] : types) {
        const auto c = make_control(type.behavior, type.params);
        CHECK((c->held_buttons(0) && c->held_buttons(0)->palm(0)) == type.params.contains("head"));
        if (!type.params.contains("head")) continue;
        CAPTURE(name);
        ++with;
        for (int hand = 0; hand < 2; ++hand) {
            // The palm in the space of the head is where the hand is drawn.
            const Pose at = c->part(hand ? "head_right" : "head_left");
            CHECK(length(at.apply({0, 0.003f, 0.097f}) - c->hand_anchor(hand).p) < 0.001f);
            for (const Head& h : heads)
                for (const char* node : {"trigger", "lower", "upper", "ministick", "rest", "handle"}) {
                    const Vec3 p{0.01f, 0.02f, 0.03f};
                    CHECK(length(c->held_buttons(hand)->pressed(std::string(node) + (hand ? "_right" : "_left"), h.shape).apply(p) - p) < 1e-5f);
                }
        }
    }
    CHECK(with == 14);
    // A pressed button sinks into the face of its own controller, mirrored for the left hand.
    const auto stick = make_control("stick", types.at("stick_basic").params);
    HandState h;
    h.palm = translation(stick->grip().center);
    stick->grab(h);
    h.upper = true;
    stick->hold(h);
    const HeadShape& frame = heads[head_for(heads, "frame")].shape;
    const Vec3 r = stick->held_buttons(1)->pressed("upper_right", frame).p, l = stick->held_buttons(0)->pressed("upper_left", frame).p;
    CHECK(length(r) == Approx(0.0015f).epsilon(0.01));
    CHECK(r.x == Approx(-l.x));
    CHECK(r.x > 0.0002f);
    CHECK(r.y < 0);
}

TEST_CASE("the flat throttle has the hand on top, mirrored for the other one") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto c = make_control("lever", types.at("throttle_flat").params);
    const Pose left = c->hand_anchor(0), right = c->hand_anchor(1);
    CHECK(c->seats_hand());
    for (const Pose& hand : {left, right}) CHECK(length(c->grip().center - hand.p) < 0.005f);
    // The palm of the left hand is on its +X side, of the right one on -X; both look down.
    CHECK(left.rotate({1, 0, 0}).y < -0.9f);
    CHECK(right.rotate({-1, 0, 0}).y < -0.9f);
    // The elbows are behind and a little outwards.
    CHECK(left.rotate({0, 0, 1}).z > 0.7f);
    CHECK(left.rotate({0, 0, 1}).x < -0.3f);
    CHECK(right.rotate({0, 0, 1}).x == doctest::Approx(-left.rotate({0, 0, 1}).x));

    // Each hand's buttons move into its own face.
    HandState h;
    h.palm = translation(c->grip().center);
    c->grab(h);
    c->hold(h);
    h.lower = true;
    c->hold(h);
    const Vec3 l = c->part("lower_left").p, r = c->part("lower_right").p;
    CHECK(length(l) == doctest::Approx(0.0015f).epsilon(0.01));
    CHECK(l.x == doctest::Approx(-r.x));
    CHECK(l.y == doctest::Approx(r.y));
    CHECK(std::fabs(l.x) > 0.0005f);
}

TEST_CASE("a grip is shaped for the hand that uses it") {
    const Profile p = parse_profile(read_json(kRoot / "tests/profiles/hosas.json"));
    Cockpit c(p, load_control_types(kRoot / "assets/controls"));
    CHECK(c.instances()[0].side() == 0);
    CHECK(c.instances()[1].side() == 1);
    std::array<HandFrame, 2> hands{};
    hands[1].state.palm = c.world(c.instances()[0]) * translation(c.instances()[0].control->grip().center);
    hands[1].valid = true;
    c.update(hands, 0.01f);
    hands[1].grip = 1;
    c.update(hands, 0.01f);
    REQUIRE(c.held_by(1) == 0);
    CHECK(c.instances()[0].side() == 1);
    hands[1].grip = 0;
    c.update(hands, 0.01f);
    CHECK(c.instances()[0].side() == 1);
}

TEST_CASE("a long stick follows the hand, not the wrist") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto c = make_control("stick", types.at("stick_center").params);
    const Vec3 rest = c->grip().center;
    HandState h;
    h.palm = translation(rest + Vec3{0.03f, 0.02f, 0.01f}) * rotation({1, 0, 0}, 50);  // caught a little beside
    const Pose start = h.palm;
    const auto at = [&](const char* name) {
        Channels ch;
        c->publish("s", ch);
        return ch.at(std::string("s.") + name).value;
    };
    const auto move = [&](Vec3 by) {
        h.palm = start;
        h.palm.p = start.p + by;
        c->hold(h);
    };
    c->grab(h);
    CHECK(at("x") == 0);
    for (const Vec3 by : {Vec3{0.06f, 0, 0}, Vec3{0, 0, 0.05f}, Vec3{-0.04f, 0, -0.05f}}) {
        move(by);
        const Vec3 went = c->grip().center - rest;
        CHECK(went.x == Approx(by.x).epsilon(0.05));
        CHECK(went.z == Approx(by.z).epsilon(0.05));
        CHECK(at("x") * by.x >= 0);  // + right
        CHECK(at("y") * by.z >= 0);  // + pulled back
    }
    move({0.2f, 0, 0});
    CHECK(at("x") == 1);
    CHECK(at("y") == 0);
    // Tilting the wrist alone does nothing, twisting it is yaw, but not the little that comes with a swing of the forearm.
    h.palm = start;
    h.palm = translation(start.p) * rotation({1, 0, 0}, 20) * translation(start.p * -1.0f) * start;
    c->hold(h);
    CHECK(at("x") == 0);
    CHECK(at("y") == 0);
    const auto twist = [&](float degrees) {
        h.palm = translation(start.p) * rotation({0, 1, 0}, -degrees) * translation(start.p * -1.0f) * start;
        c->hold(h);
        return at("twist");
    };
    CHECK(twist(8) == 0);
    CHECK(twist(35) == Approx(1).epsilon(0.02));
    CHECK_THROWS(make_control("stick", [&] { json p = types.at("stick_center").params; p["lean"] = "foot"; return p; }()));
}

TEST_CASE("the collective rises about its axis and stays where it is left") {
    const auto types = load_control_types(kRoot / "assets/controls");
    json p = types.at("collective_basic").params;
    const auto c = make_control("collective", p);
    const Vec3 pivot = vec3(p.at("pivot")), low = c->grip().center;
    const auto value = [&] {
        Channels ch;
        c->publish("c", ch);
        return ch.at("c.value").value;
    };
    HandState h;
    h.hand = 0;
    h.palm = translation(low + Vec3{0.02f, -0.01f, 0.02f});  // caught a little beside
    const Vec3 start = h.palm.p;
    c->grab(h);
    CHECK(value() == 0);
    h.palm.p = start + Vec3{0, 0.1f, 0};
    c->hold(h);
    const float half = value();
    CHECK(half == Approx(0.5f).epsilon(0.1));
    CHECK(c->grip().center.y - low.y == Approx(0.1f).epsilon(0.1));
    CHECK(length(c->grip().center - pivot) == Approx(length(low - pivot)));
    CHECK(c->hand_anchor(0).rotate({0, 0, -1}).y > 0.4f);  // the hand tilts with it

    c->release(0);
    CHECK(value() == half);
    h.palm = translation(c->grip().center);
    c->grab(h);
    CHECK(value() == Approx(half));
    h.palm.p.y += 0.5f;  // far past the stop, and the way back counts at once
    c->hold(h);
    CHECK(value() == 1);
    h.palm.p.y -= 0.05f;
    c->hold(h);
    CHECK(value() < 1);
    p["swing_deg"] = -5;
    CHECK_THROWS(make_control("collective", p));
}

TEST_CASE("a stick that does not return keeps its lean and goes on from there") {
    const auto types = load_control_types(kRoot / "assets/controls");
    for (const char* type : {"stick_center", "stick_basic"}) {
        CAPTURE(type);
        json p = types.at(type).params;
        p["returns"] = false;
        const auto c = make_control("stick", p);
        const auto at = [&](const char* name) {
            Channels ch;
            c->publish("s", ch);
            return ch.at(std::string("s.") + name).value;
        };
        const bool by_hand = p.value("lean", "wrist") == "hand";
        const auto lean = [&](HandState& h, float forward, float right) {  // metres or tens of degrees
            if (by_hand) h.palm.p = h.palm.p + Vec3{right, 0, -forward};
            else h.palm = translation(h.palm.p) * rotation({1, 0, 0}, -forward * 200) * rotation({0, 0, 1}, -right * 200) * translation(h.palm.p * -1.0f) * h.palm;
        };
        HandState h;
        h.palm = translation(c->grip().center);
        c->grab(h);
        lean(h, 0.04f, 0.03f);
        c->hold(h);
        const float x = at("x"), y = at("y");
        CHECK(x > 0.05f);
        CHECK(y < -0.1f);
        c->release();
        CHECK(at("x") == x);
        CHECK(at("y") == y);
        for (int i = 0; i < 20; ++i) {  // taking it again and again moves nothing
            h.palm = translation(c->grip().center);
            c->grab(h);
            c->release();
        }
        CHECK(at("x") == Approx(x).epsilon(0.001));
        CHECK(at("y") == Approx(y).epsilon(0.001));
        h.palm = translation(c->grip().center);
        c->grab(h);
        lean(h, 0.02f, 0);
        c->hold(h);
        CHECK(at("y") < y - 0.05f);
        lean(h, -0.06f, -0.03f);  // back to the middle
        c->hold(h);
        CHECK(std::fabs(at("x")) < 0.03f);
        CHECK(std::fabs(at("y")) < 0.03f);
    }
}

TEST_CASE("the mode lever goes from position to position, its trigger is the thrust") {
    const auto types = load_control_types(kRoot / "assets/controls");
    json p = types.at("mode_lever").params;
    p["positions"] = 5;
    p["marks"] = {"REV", "NORM", "TURBO", "CRUISE", "SUPRA"};
    p["trigger"] = {"back", "forward", "forward", "button", "button"};
    p["lever"] = {"stays", "stays", "stays", "stiff", "springs"};
    p["initial"] = 2;
    auto c = make_control("mode_lever", p);
    HandState h;
    std::map<std::string, int> seen;  // frames in which a channel was on
    const auto run = [&](float seconds, bool held = true) {
        for (int i = 0; i < std::lround(seconds / kDt); ++i) {
            if (held) c->hold(h);
            c->tick(kDt);
            Channels ch;
            c->publish("m", ch);
            for (const auto& [name, one] : ch) seen[name] += one.value > 0.5f;
        }
    };
    const auto at = [&](const std::string& name) {
        Channels ch;
        c->publish("m", ch);
        return ch.at("m." + name).value;
    };
    const auto take = [&] {
        h.palm = translation(c->grip().center);
        c->grab(h);
        run(0.1f);
    };
    CHECK(at("pos_2") == 1);
    take();
    h.trigger = 1;
    run(0.1f);
    CHECK(at("thrust") == Approx(1));
    CHECK(at("trigger") == 0);  // no button there
    CHECK(c->lit("trigger_right"));

    // One step is 4 cm. Full ahead does not become full astern: the trigger has to be let go first.
    h.palm.p.z += 0.03f;
    run(0.3f);
    CHECK(at("pos_1") == 1);
    CHECK(at("thrust") == 0);
    h.trigger = 0;
    run(0.05f);
    h.trigger = 0.525f;
    run(0.05f);
    CHECK(at("thrust") == Approx(-0.5f));
    h.palm.p.z += 0.3f;  // pushing past the end is not to be undone
    run(0.1f);
    h.palm.p.z -= 0.03f;
    h.trigger = 0;
    run(0.3f);
    CHECK(at("pos_2") == 1);

    // Pushed through quickly: the game does not see what was on the way.
    seen.clear();
    h.palm.p.z -= 0.04f;
    run(0.05f);
    CHECK(at("pos_2") == 1);
    h.palm.p.z -= 0.04f;  // stiff: this is not enough
    run(0.3f);
    CHECK(at("pos_3") == 1);
    seen.clear();
    h.palm.p.z -= 0.025f;
    run(0.05f);
    h.palm.p.z -= 0.04f;
    run(0.4f);
    CHECK(at("pos_5") == 1);
    CHECK(seen["m.pos_4"] == 0);
    CHECK(seen["m.enter_4"] == 0);
    CHECK(seen["m.leave_3"] > 5);
    CHECK(seen["m.enter_5"] > 5);
    CHECK(at("enter_5") == 0);  // short
    h.trigger = 1;
    run(0.1f);
    CHECK(at("trigger") == 1);
    CHECK(at("thrust") == 0);

    // It springs back to where it was before.
    h.trigger = 0;
    c->release();
    run(0.4f, false);
    CHECK(at("pos_4") == 1);
    CHECK(length(c->grip().center - (vec3(p["grip"]["center"]) + Vec3{0, 0, -0.12f})) < 0.001f);

    // The thrust that stays: the deepest pull, until the lower button.
    p["thrust"] = "kept";
    c = make_control("mode_lever", p);
    take();
    h.trigger = 0.525f;
    run(0.05f);
    h.trigger = 0;
    run(0.05f);
    CHECK(at("thrust") == Approx(0.5f));
    c->release();
    run(0.2f, false);
    CHECK(at("thrust") == Approx(0.5f));
    take();
    h.lower = true;
    run(0.05f);
    CHECK(at("thrust") == 0);
    CHECK(at("lower") == 0);

    p["positions"] = 2;  // fewer than it starts at is no error, the menu does that
    p["initial"] = 5;
    CHECK_NOTHROW(make_control("mode_lever", p));
    for (const auto& [key, wrong] : std::map<std::string, json>{{"positions", 8}, {"initial", 0}, {"thrust", "x"}, {"trigger", {"up"}}, {"lever", {"x"}}, {"trigger", "back"}}) {
        CAPTURE(key);
        json bad = p;
        bad[key] = wrong;
        CHECK_THROWS(make_control("mode_lever", bad));
    }
}

TEST_CASE("the positions of a mode lever stand where they are put") {
    json p = load_control_types(kRoot / "assets/controls").at("mode_lever").params;
    p["positions"] = 4;
    p["places"] = {0, 40, 80, 100};
    p["lever"] = {"stays", "stays", "stiff", "stiff"};
    p["initial"] = 2;
    const auto c = make_control("mode_lever", p);
    // Which position the hand gets to that moves from the second one to this place, %.
    const auto reached = [&](float percent) {
        const auto fresh = make_control("mode_lever", p);
        HandState h;
        h.palm = translation(fresh->grip().center);
        fresh->grab(h);
        for (int i = 0; i < 60; ++i) {
            h.palm.p.z -= 0.16f * (percent - 40) / 100 / 60;
            fresh->hold(h);
            fresh->tick(kDt);
        }
        for (int i = 0; i < 30; ++i) fresh->tick(kDt);
        Channels ch;
        fresh->publish("m", ch);
        for (int n = 1; n <= 4; ++n)
            if (ch.at("m.pos_" + std::to_string(n)).value == 1) return n;
        return 0;
    };
    CHECK(reached(0) == 1);
    CHECK(reached(14) == 1);
    CHECK(reached(20) == 2);
    CHECK(reached(75) == 2);
    CHECK(reached(82) == 3);
    CHECK(reached(100) == 3);  // the last one is stiff too
    CHECK(reached(115) == 4);
    const auto lies = [&](float percent) { return length(c->grip().center - (vec3(p["grip"]["center"]) + Vec3{0, 0, -0.16f * percent / 100})) < 0.001f; };
    CHECK(lies(40));
    for (const json& odd : {json{50, 40, 30, 20}, json{100, 100, 100, 100}, json{0, 0, 0, 0}, json{60}}) {  // put in a row
        p["places"] = odd;
        const auto all = behavior("mode_lever").mark_settings[0].row(p);
        for (size_t n = 1; n < all.size(); ++n) CHECK(all[n] - all[n - 1] >= 9.99f);
        CHECK(all.front() >= 0);
        CHECK(all.back() <= 100);
    }
    for (const json& wrong : {json{0, 120}, json(5)}) {
        p["places"] = wrong;
        CHECK_THROWS(make_control("mode_lever", p));
    }
}
