#include <doctest.h>

#include "interact/cockpit.h"

using namespace anycockpit;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;

struct Handle {
    std::unique_ptr<Cockpit> c;
    std::array<HandFrame, 2> hands;
    Vec3 start;
    int presses = 0;
    bool was = false;

    explicit Handle(const nlohmann::json& params = nlohmann::json::object()) {
        Profile p;
        p.controls = {{"eject", "pull_handle", with_angles({0, -0.5f, -0.3f}, {0, 30, 0}), params}};
        c = std::make_unique<Cockpit>(p, load_control_types(kRoot / "assets/controls"));
        c->seat({});
        for (HandFrame& h : hands) h.valid = true, h.state.palm = h.aim = translation({0, 5, 0}), h.fingertip = {0, 5, 0};
        step();
    }
    bool on() const { return c->channels().at("eject.on").value == 1; }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) {
            c->update(hands, 1 / 72.0f);
            presses += on() && !was;
            was = on();
        }
    }
    void take() {
        const auto& i = c->instances()[0];
        start = c->world(i).apply(i.control->grip().center);
        hands[1].state.palm.p = start;
        hands[1].grip = 0;
        step();
        hands[1].grip = 1;
        step();
        REQUIRE(c->held_by(1) == 0);
    }
    void pull(float metres) {  // out of the panel
        const Vec3 from = hands[1].state.palm.p, out = c->world(c->instances()[0]).rotate({0, 1, 0});
        for (int i = 1; i <= 30; ++i) hands[1].state.palm.p = from + out * (metres * static_cast<float>(i) / 30), step();
    }
    void let_go() { hands[1].grip = 0, step(72); }
};

}  // namespace

TEST_CASE("pull handle: only a pull to the end counts, then it goes back") {
    Handle h;
    CHECK_FALSE(h.on());
    h.take();
    h.pull(0.05f);
    CHECK_FALSE(h.on());
    h.let_go();
    h.take();
    h.pull(0.1f);
    CHECK(h.on());
    h.step(100);
    CHECK(h.on());
    h.let_go();
    CHECK_FALSE(h.on());
    CHECK(h.presses == 1);
}

TEST_CASE("pull handle: stays out until it is pushed in") {
    Handle h({{"stays", true}});
    h.take();
    h.pull(0.04f);
    h.let_go();
    CHECK_FALSE(h.on());
    h.take();
    h.pull(0.08f);
    h.let_go();
    CHECK(h.on());
    h.take();
    h.pull(-0.08f);
    h.let_go();
    CHECK_FALSE(h.on());
    CHECK(h.presses == 1);
}

TEST_CASE("pull handle: one press or three, however long it is held") {
    for (const auto& [signal, presses] : {std::pair{"once", 1}, {"three", 3}}) {
        Handle h({{"signal", signal}});
        h.step(100);
        CHECK(h.presses == 0);
        h.take();
        h.pull(0.08f);
        h.step(200);
        CHECK_FALSE(h.on());
        CHECK(h.presses == presses);
        h.let_go();
        CHECK(h.presses == presses);
    }
    CHECK_THROWS(Handle({{"signal", "twice"}}));
}
