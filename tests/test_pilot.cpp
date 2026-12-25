#include <doctest.h>

#include "core/frame_stats.h"
#include "session/pilot.h"

using namespace anycockpit;
using doctest::Approx;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
constexpr float kDt = 1 / 72.0f;

struct Recorder final : IOutput {  // what a game would get
    std::map<std::string, float>& state;
    int& released;
    Rumble motors;
    Recorder(std::map<std::string, float>& s, int& r) : state(s), released(r) {}
    std::string scheme() const override { return "vjoy"; }
    void apply(const std::map<std::string, float>& s) override { state = s; }
    void release_all() override { state.clear(), ++released; }
    Rumble rumble() const override { return motors; }
};

struct Rig {
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "anycockpit_test_pilot";
    std::unique_ptr<Cockpit> cockpit;
    std::unique_ptr<Editor> editor;
    std::unique_ptr<Pilot> pilot;
    std::map<std::string, float> game;
    int released = 0;
    Outputs outputs;
    PilotInput in;

    Rig() {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        std::filesystem::copy_file(kRoot / "tests/profiles/hotas.json", folder / "hotas.json");
        const Profile p = parse_profile(read_json(folder / "hotas.json"));
        cockpit = std::make_unique<Cockpit>(p, load_control_types(kRoot / "assets/controls"));
        editor = std::make_unique<Editor>(*cockpit, p, folder / "hotas.json", Memory{}, folder / "user.memory");
        pilot = std::make_unique<Pilot>(*cockpit, *editor);
        outputs.push_back(std::make_unique<Recorder>(game, released));
        for (HandFrame& h : in.hands) {
            h.valid = true;
            h.state.palm = h.aim = translation({0, 5, 0}) * rotation({1, 0, 0}, 90);
            h.fingertip = {0, 5, 0};
        }
        pilot->seat(in.head);
        step();
    }
    ~Rig() { std::filesystem::remove_all(folder); }

    PilotOutput step() { return pilot->frame(in, kDt, outputs); }
    int find(const std::string& id) const {
        for (size_t i = 0; i < cockpit->instances().size(); ++i)
            if (cockpit->instances()[i].id == id) return static_cast<int>(i);
        throw std::runtime_error("no " + id);
    }
    void take(int hand, const std::string& id) {
        const auto& i = cockpit->instances()[find(id)];
        in.hands[hand].state.palm = in.hands[hand].aim = translation(cockpit->world(i).apply(i.control->grip().center));
        step();
        in.hands[hand].grip = 1;
    }
};

}  // namespace

TEST_CASE("pilot: from the hand to the game and back") {
    Rig r;
    CHECK(r.game.at("1:button:1") == 0);
    CHECK_FALSE(r.step().hide[1]);
    r.take(1, "stick");
    PilotOutput out = r.step();
    REQUIRE(r.cockpit->held_by(1) == r.find("stick"));
    CHECK(out.events[1].strength > 0);  // felt and heard
    CHECK(out.vibration[1].strength == Approx(out.events[1].strength * r.editor->profile().haptics));
    CHECK(out.hide[1]);
    r.in.hands[1].state.trigger = 1;
    r.step();
    CHECK(r.game.at("1:button:1") == 1);
    r.pilot->release(r.outputs);
    CHECK(r.game.empty());
    CHECK(r.cockpit->held_by(1) < 0);
}

TEST_CASE("pilot: vibration can be turned off, the sound stays") {
    Rig r;
    r.editor->adjust([](Profile& p) { p.haptics = 0; });
    r.take(1, "stick");
    const PilotOutput out = r.step();
    CHECK(out.events[1].strength > 0);
    CHECK(out.vibration[1].strength == 0);
}

TEST_CASE("pilot: the game shakes only the hand that holds a control") {
    Rig r;
    r.editor->adjust([](Profile& p) { p.haptics = 0; });  // its own strength
    static_cast<Recorder&>(*r.outputs[0]).motors = {1, 0};
    r.take(1, "stick");
    float left = 0, right = 0;
    for (int i = 0; i < 20; ++i) {
        const PilotOutput out = r.step();
        left = std::max(left, out.vibration[0].strength), right = std::max(right, out.vibration[1].strength);
    }
    CHECK(left == 0);
    CHECK(right == Approx(0.5f));
    r.editor->adjust([](Profile& p) { p.game_vibration = 0; });
    for (int i = 0; i < 20; ++i) CHECK(r.step().vibration[1].strength == 0);
}

TEST_CASE("pilot: both thumbsticks held for a second recentre once") {
    Rig r;
    const Vec3 before = r.cockpit->world(r.cockpit->instances()[0]).p;
    r.in.head = translation({1, 0, 0});
    for (HandFrame& h : r.in.hands) h.state.stick_click = true;
    int times = 0;
    float at = 0;
    for (int i = 0; i < 200; ++i) {
        const PilotOutput out = r.step();
        if (!out.recentred) continue;
        ++times;
        at = static_cast<float>(i + 1) * kDt;
        CHECK(out.vibration[0].strength > 0);
        CHECK(out.vibration[1].strength > 0);
    }
    CHECK(times == 1);
    CHECK(at == Approx(1).epsilon(0.03));
    CHECK(r.cockpit->world(r.cockpit->instances()[0]).p.x == Approx(before.x + 1));

    r.in.hands[0].state.stick_click = false;
    r.step();
    r.in.hands[0].state.stick_click = true;
    for (int i = 0; i < 80; ++i) times += r.step().recentred;
    CHECK(times == 2);  // let go and held again
}

TEST_CASE("pilot: with a control in the hand the thumbsticks do not recentre, the window does") {
    Rig r;
    r.take(1, "stick");
    r.step();
    REQUIRE(r.cockpit->held_by(1) >= 0);
    for (HandFrame& h : r.in.hands) h.state.stick_click = true;
    for (int i = 0; i < 100; ++i) CHECK_FALSE(r.step().recentred);
    r.pilot->recentre();
    CHECK(r.step().recentred);
    CHECK_FALSE(r.step().recentred);
}

TEST_CASE("pilot: changed bindings leave nothing pressed") {
    Rig r;
    const int before = r.released;
    r.step();
    CHECK(r.released == before);
    r.editor->open("hotas");  // loads anew
    r.step();
    CHECK(r.released == before + 1);
}

TEST_CASE("frame statistics") {
    FrameStats s(1);
    for (int i = 0; i < 9; ++i) s.pass(0.1f), s.add(0.1f, 10, i == 4 ? 50.0f : 2.0f);
    CHECK_FALSE(s.take());
    s.pass(0.2f), s.add(0.2f, 10, 2);  // twice as long as a frame should take
    const auto r = s.take();
    REQUIRE(r);
    CHECK(r->fps == Approx(10 / 1.1f));
    CHECK(r->late == 1);
    CHECK(r->worst_ms == Approx(200));
    CHECK(r->gpu_ms == 2);  // one bad frame does not count
    CHECK_FALSE(s.take());
}
