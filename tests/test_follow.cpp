#include <doctest.h>

#include <algorithm>

#include "core/device.h"
#include "editor/check.h"
#include "editor/editor.h"
#include "session/pilot.h"

using namespace anycockpit;
using doctest::Approx;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
constexpr float kDt = 1 / 72.0f;

struct Rig {
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "anycockpit_test_follow";
    std::unique_ptr<Cockpit> cockpit;
    std::unique_ptr<Editor> editor;
    std::unique_ptr<Pilot> pilot;
    PilotInput in;

    Rig() {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        std::filesystem::copy_file(kRoot / "tests/profiles/hotas.json", folder / "hotas.json");
        const Profile p = parse_profile(read_json(folder / "hotas.json"));
        cockpit = std::make_unique<Cockpit>(p, load_control_types(kRoot / "assets/controls"));
        editor = std::make_unique<Editor>(*cockpit, p, folder / "hotas.json", Memory{}, folder / "user.memory");
        pilot = std::make_unique<Pilot>(*cockpit, *editor);
        pilot->seat({});
        for (int i = 0; i < 2; ++i) away(i);
        in.devices = {{"{1}", "Stick"}, {"{2}", "Throttle"}};
        editor->pin(translation({0, 2, -0.4f}));
        step();
    }
    ~Rig() { std::filesystem::remove_all(folder); }

    void away(int hand) {
        HandFrame f;
        f.valid = true;
        f.state.palm = f.aim = translation({0, 5, 0}) * rotation({1, 0, 0}, 90);
        f.fingertip = {0, 5, 0};
        in.hands[hand] = f;
    }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) pilot->frame(in, kDt, {});
    }
    void tap(const std::string& text, int hand = 1) {
        CAPTURE(text);
        const int pad = editor->menu().pad_of(text);
        REQUIRE(pad >= 0);
        const Vec3 at = cockpit->menu_pose().apply(editor->menu().pads()[pad].center);
        for (const float height : {0.02f, -0.004f, -0.004f, 0.02f}) {
            in.hands[hand].fingertip = at + Vec3{0, height, 0};
            step();
        }
        away(hand);
        step();
    }
    int index(const std::string& id) const {
        for (size_t n = 0; n < cockpit->instances().size(); ++n)
            if (cockpit->instances()[n].id == id) return static_cast<int>(n);
        return -1;
    }
    const Cockpit::Instance& at(const std::string& id) const { return cockpit->instances()[index(id)]; }
    void open(const std::string& id) {
        cockpit->select(index(id));
        tap("Control");
        if (editor->menu().pad_of("Bindings") < 0) return tap("Follows a real one");
        tap("Bindings");
        tap("Follow a real joystick or throttle");
    }
    // As a hand does, not in one frame.
    void move(int device, int axis, float to) {
        float& v = in.devices[device].axes[axis];
        const float from = v;
        for (int i = 1; i <= 20; ++i) v = from + (to - from) * static_cast<float>(i) / 20, step();
    }
};

}  // namespace

TEST_CASE("the axis that the player moves is found") {
    std::vector<RealDevice> d{{"{1}", "Stick"}, {"{2}", "Throttle"}};
    Search search(false);
    CHECK(!search.update(d));
    d[1].axes[2] = -1;  // the first true value of a device that has just been opened
    CHECK(!search.update(d));
    std::optional<Source> found;
    for (int i = 0; i < 40 && !found; ++i) {
        d[0].axes[0] = 0.2f * static_cast<float>(i % 2);  // trembles
        d[1].axes[2] += 0.05f;
        found = search.update(d);
    }
    REQUIRE(found);
    CHECK(*found == Source{"Throttle", "{2}", 2, -1, false});

    Search button(true);
    d[0].buttons[4] = true;  // a switch that was on before
    CHECK(!button.update(d));
    CHECK(!button.update(d));
    d[0].buttons[7] = true;
    found = button.update(d);
    REQUIRE(found);
    CHECK(found->button == 7);
    CHECK(found->name() == "8");
}

TEST_CASE("what is followed is kept in the profile") {
    const Source s{"Stick", "{1}", 5, -1, true};
    const auto f = follow_from({{"follows", {{"twist", to_json(s)}, {"trigger", {{"device", "Stick"}, {"button", 1}}}, {"travel", 0.5}}}});
    CHECK(f.sources.at("twist") == s);
    CHECK(f.sources.at("trigger").button == 0);
    CHECK(f.travel == Approx(0.5f));
    CHECK(follow_from(nlohmann::json::object()).sources.empty());
    CHECK_THROWS(follow_from({{"follows", {{"x", {{"device", "Stick"}, {"axis", "Q"}}}}}}));
    CHECK_THROWS(follow_from({{"follows", {{"x", {{"device", "Stick"}, {"button", 0}}}}}}));

    std::vector<RealDevice> d{{"{9}", "Stick"}};  // another computer: found by its name
    d[0].axes[5] = 0.5f;
    CHECK(read(d, s) == Approx(-0.5f));
    d.insert(d.begin(), {"{1}", "Stick"});
    CHECK(read(d, s) == Approx(0));
    CHECK(!read({}, s));
}

TEST_CASE("a joystick follows the real one") {
    Rig r;
    r.open("stick");
    r.tap("Roll: -");
    r.move(0, 0, 0.8f);
    CHECK(r.editor->profile().controls[r.index("stick")].params["follows"]["x"] == nlohmann::json{{"device", "Stick"}, {"id", "{1}"}, {"axis", "X"}});
    r.tap("Pitch: -");
    r.move(0, 1, -0.8f);  // this one goes down when it is pulled
    r.tap("Trigger: -");
    r.in.devices[0].buttons[2] = true;
    r.step();
    CHECK(r.editor->menu().has("Roll: axis X"));
    CHECK(r.editor->menu().has("Trigger: button 3"));

    const auto handle = [&] { return r.at("stick").control->grip().center; };
    r.in.devices[0] = {"{1}", "Stick"};
    r.step();
    const Vec3 centre = handle();
    r.in.devices[0].axes[0] = 1;
    r.step();
    CHECK(handle().x > centre.x + 0.03f);
    r.in.devices[0].axes = {0, -1};
    r.step();
    CHECK(handle().z > centre.z + 0.03f);  // towards the pilot
    CHECK(!r.at("stick").control->lit("trigger"));
    r.in.devices[0].buttons[2] = true;
    r.step(2);
    CHECK(r.at("stick").control->lit("trigger"));

    // The game gets the real one, and no hand can take this one.
    CHECK(r.cockpit->channels().count("stick.x") == 0);
    CHECK(r.cockpit->channels().count("throttle.value") == 1);
    r.in.hands[1].state.palm = translation(r.cockpit->world(r.at("stick")).apply(handle()));
    r.step();
    r.in.hands[1].grip = 1;
    r.step();
    CHECK(r.cockpit->held_by(1) < 0);
    r.away(1);
    r.step(2);

    r.in.devices.clear();
    r.step();
    CHECK(r.cockpit->misses_device());
    CHECK(r.editor->menu().has("Not connected: Stick"));
    CHECK(handle().x == Approx(centre.x));

    r.tap("Do not follow");
    CHECK(!r.cockpit->follows_any());
    CHECK(r.cockpit->channels().count("stick.x") == 1);
}

TEST_CASE("a throttle follows the real one") {
    Rig r;
    r.in.devices[1].axes[6] = 1;  // pulled back
    r.open("throttle");
    r.tap("Lever: -");
    r.move(1, 6, -1);
    CHECK(r.editor->menu().has("Lever: axis SL0"));
    const auto z = [&] { return r.at("throttle").control->grip().center.z; };
    const float forward = z();
    r.in.devices[1].axes[6] = 1;
    r.step();
    CHECK(z() - forward == Approx(0.16f));
    r.in.devices[1].axes[6] = 0.1f;
    r.step();
    CHECK(z() - forward == Approx(0.088f));  // no detent
    r.tap("-", 1);  // the shorter way of the real one
    CHECK(r.at("throttle").follow.travel == Approx(0.95f));

    r.tap("Lever: axis SL0");
    r.tap("Other way round");
    r.in.devices[1].axes[6] = 1;
    r.step();
    CHECK(z() - forward == Approx(0.004f));
    r.tap("Lever: axis SL0");
    r.tap("Nothing");
    CHECK(!r.cockpit->follows_any());
    CHECK(!r.editor->profile().controls[r.index("throttle")].params.contains("follows"));
}

TEST_CASE("the check knows controls that follow") {
    auto file = read_json(kRoot / "tests/profiles/hotas.json");
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto says = [&](const std::string& text) {
        const auto found = check_profile(file, types);
        return std::any_of(found.begin(), found.end(), [&](const Finding& f) { return f.text.find(text) != std::string::npos; });
    };
    for (auto& c : file["controls"])
        if (c["id"] == "stick") c["params"]["follows"] = {{"x", {{"device", "Stick"}, {"axis", "X"}}}, {"nose", {{"device", "Stick"}, {"axis", "Y"}}}};
    CHECK(says("no \"nose\""));
    CHECK(says("its bindings are not used"));
    CHECK(!says("unknown field"));
}

TEST_CASE("the handle is put into the hand and stays with the real joystick") {
    Rig r;
    r.open("stick");
    r.tap("Roll: -");
    r.move(0, 0, 1);
    r.in.devices[0].axes[0] = 0;
    r.step();

    const Pose real = translation({0.3f, -0.4f, -0.5f});  // the palm on it
    r.in.hands[1].state.palm = real;
    r.in.hands[1].fingertip = real.p;
    r.tap("Put it into my hand", 0);
    const auto palm = [&] { return r.cockpit->world(r.at("stick")).apply(r.at("stick").control->hand_anchor(1).p); };
    CHECK(length(palm() - real.p) < 0.001f);

    // Whatever this hand does, it does to the real one.
    r.in.hands[1].grip = r.in.hands[1].state.trigger = 1;
    r.step(3);
    CHECK(r.cockpit->held_by(1) < 0);
    CHECK(r.cockpit->pointer(1).instance < 0);
    CHECK(r.cockpit->hidden_from_game(1));

    // It stays when the cockpit is moved, and the rest goes.
    const auto throttle = [&] { return r.cockpit->world(r.at("throttle")).p; };
    const Vec3 before = throttle();
    r.cockpit->seat(translation({0.1f, 0.05f, 0}));
    CHECK(length(palm() - real.p) < 0.001f);
    CHECK(length(throttle() - before) > 0.1f);

    // Moved by hand it stays where it is put.
    r.away(1);
    r.step(30);
    r.cockpit->set_editing(true);
    r.in.hands[1].state.palm = translation(r.cockpit->world(r.at("stick")).apply(r.at("stick").type.center));
    r.step();
    r.in.hands[1].grip = 1;
    r.step();
    r.in.hands[1].state.palm.p.y += 0.033f;
    r.step();
    r.in.hands[1].grip = 0;
    r.step(2);
    CHECK(palm().y == Approx(real.p.y + 0.033f).epsilon(0.01));
    r.cockpit->set_editing(false);
    r.cockpit->seat({});
    CHECK(palm().y == Approx(real.p.y + 0.033f).epsilon(0.01));

    // Saved and loaded.
    const Profile again = parse_profile(nlohmann::json::parse(to_text(r.editor->profile()), nullptr, true, true), r.cockpit->types());
    Cockpit other(again, r.cockpit->types());
    other.seat(translation({-0.2f, 0, 0.1f}));
    CHECK(length(other.world(other.instances()[r.index("stick")]).apply(r.at("stick").control->hand_anchor(1).p) - palm()) < 0.001f);

    // The room has jumped: it goes with the others.
    r.cockpit->seat(translation({3, 0, 0}));
    CHECK(palm().x > 3);
}
