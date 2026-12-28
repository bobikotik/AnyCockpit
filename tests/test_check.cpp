#include <doctest.h>

#include <fstream>
#include <iterator>
#include <set>

#include "controls/control.h"
#include "editor/assign.h"
#include "editor/check.h"

using namespace anycockpit;
using nlohmann::json;

namespace {

const std::filesystem::path kRoot = ANYCOCKPIT_ROOT;
const auto& types() {
    static const auto all = load_control_types(kRoot / "assets/controls");
    return all;
}

int count(const std::vector<Finding>& found, Finding::Kind kind, const std::string& text = "") {
    return static_cast<int>(std::count_if(found.begin(), found.end(), [&](const Finding& f) { return f.kind == kind && f.text.find(text) != std::string::npos; }));
}

json good() {
    return {{"version", 1}, {"name", "x"}, {"games", {"X.exe"}},
            {"controls", {{{"id", "stick"}, {"type", "stick_basic"}, {"position", {0.32, -0.53, -0.37}}},
                          {{"id", "b"}, {"type", "button_round"}, {"position", {0, -0.4, -0.5}}, {"rotation", {0, 50, 0}}, {"params", {{"label", "B"}}}}}},
            {"bindings", {{{"channel", "stick.x"}, {"target", "xbox:1:axis:LX"}}, {{"channel", "b.press"}, {"target", "key:LCtrl+G"}}}}};
}

}  // namespace

using Kind = Finding::Kind;

TEST_CASE("check: nothing wrong with a good profile, nor with those that come with AnyCockpit") {
    CHECK(count(check_profile(good(), types()), Kind::Error) == 0);
    CHECK(count(check_profile(good(), types()), Kind::Warning) == 0);
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(kRoot / "templates")) files.push_back(e.path());
    for (const auto& game : std::filesystem::directory_iterator(kRoot / "examples"))
        for (const auto& e : std::filesystem::directory_iterator(game)) files.push_back(e.path());
    for (const auto& e : std::filesystem::directory_iterator(kRoot / "templates/blank")) files.push_back(e.path());
    for (const auto& file : files) {
        if (file.extension() != ".json") continue;
        CAPTURE(file.string());
        for (const Finding& f : check_profile(read_json(file), types())) {
            CAPTURE(f.text);
            CHECK(f.kind != Kind::Error);
            CHECK(f.kind != Kind::Warning);
        }
    }
}

TEST_CASE("check: what does not work is an error") {
    const auto broken = [](auto&& change) {
        json p = good();
        change(p);
        return check_profile(p, types());
    };
    CHECK(count(broken([](json& p) { p["controls"][0]["type"] = "stick_f16"; }), Kind::Error, "stick_f16") == 1);
    CHECK(count(broken([](json& p) { p["bindings"][0]["channel"] = "stick.roll"; }), Kind::Error, "stick.roll") == 1);
    CHECK(count(broken([](json& p) { p.erase("bindings"); }), Kind::Error) == 1);
    CHECK(count(broken([](json& p) { p["controls"][0]["params"] = {{"ministick", "both"}}; }), Kind::Error, "ministick") == 1);
    for (const char* target : {"xbox:1:axis:X", "xbox:2:button:A", "vjoy:3:axis:X", "vjoy:1:axis:LX", "vjoy:1:button:129", "vjoy:1:button:0",
                               "vjoy:1:button:", "vjoy:1:button:a", "key:Foo", "key:", "A", "", "midi:1:axis:X", "vjoy:1:axis"}) {
        CAPTURE(target);
        CHECK(count(broken([&](json& p) { p["bindings"][0]["target"] = target; }), Kind::Error) == 1);
    }
}

TEST_CASE("check: what is probably a mistake is a warning") {
    const auto warned = [](const std::string& text, auto&& change) {
        json p = good();
        change(p);
        const auto found = check_profile(p, types());
        CAPTURE(text);
        CHECK(count(found, Kind::Error) == 0);
        CHECK(count(found, Kind::Warning) == 1);
        CHECK(count(found, Kind::Warning, text) == 1);
    };
    warned("\"opacty\"", [](json& p) { p["opacty"] = 1; });
    warned("\"lable\"", [](json& p) { p["controls"][1]["params"]["lable"] = "B"; });
    warned("\"inverted\"", [](json& p) { p["bindings"][0]["inverted"] = true; });
    warned("out of reach", [](json& p) { p["controls"][1]["position"] = {0, -0.4, -1.2}; });
    warned("behind the back", [](json& p) { p["controls"][0]["position"] = {0.3, -0.5, 0.3}; });
    warned("from the eyes", [](json& p) { p["controls"][1]["rotation"] = {0, -60, 0}; });
    warned("not bound", [](json& p) { p["bindings"].erase(1); });
    warned("half pressed", [](json& p) { p["bindings"][0]["target"] = "xbox:1:axis:RT"; });
    warned("one direction", [](json& p) { p["bindings"][0]["target"] = "xbox:1:button:RB"; });
    warned("too close", [](json& p) {
        json twin = p["controls"][1];
        twin["id"] = "c";
        twin["position"][0] = 0.02;
        p["controls"].push_back(twin);
        p["bindings"].push_back({{"channel", "c.press"}, {"target", "key:H"}});
    });
    warned("half of the travel", [](json& p) {
        p["controls"].push_back({{"id", "t"}, {"type", "throttle_basic"}, {"position", {-0.38, -0.5, -0.37}}, {"params", {{"mode", "one-sided"}}}});
        p["bindings"].push_back({{"channel", "t.value"}, {"target", "xbox:1:axis:RT"}, {"part", "+"}});
    });
    warned("no panel", [](json& p) { p["controls"][1]["panel"] = "grid"; });
}

TEST_CASE("the reference in templates/ is up to date") {
    std::ifstream file(kRoot / "templates/REFERENCE.md", std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(file), {}};
    std::erase(text, '\r');
    // If this fails: build\bin\AnyCockpit-cli.exe --describe templates\REFERENCE.md
    CHECK((text == describe(types())));
}

TEST_CASE("every channel has a name for people, so a new control is not forgotten") {
    for (const auto& [id, type] : types()) {
        CAPTURE(id);
        const Behavior& b = behavior(type.behavior);
        for (const json& params : {type.params, all_params(type, b.all_channels)}) {
            const auto control = make_control(type.behavior, params);
            if (!control->default_bindings("").empty()) continue;  // keys, called by what they send
            Channels channels;
            control->publish("c", channels);
            for (const auto& [name, c] : channels) {
                CAPTURE(name);
                CHECK(channel_name(name) != name.substr(name.rfind('.') + 1));
            }
        }
    }
}

TEST_CASE("check: a setting that belongs to another behaviour has no effect") {
    json p = good();
    p["controls"][0]["params"]["marks"] = {"ONE"};  // of a rotary switch
    CHECK(count(check_profile(p, types()), Kind::Warning, "marks") == 1);
}

TEST_CASE("behaviours describe themselves") {
    std::set<std::string> names;
    for (const Behavior& b : behaviors()) {
        CAPTURE(b.name);
        CHECK(names.insert(b.name).second);
        CHECK(b.make != nullptr);
        CHECK(std::any_of(types().begin(), types().end(), [&](const auto& t) { return t.second.behavior == b.name; }));
    }
    CHECK(behavior("catapult").make == nullptr);
    CHECK_THROWS(make_control("catapult", json::object()));
}

TEST_CASE("free channels: one way to use marks is enough, a switch names what it has left") {
    json p{{"version", 1}, {"name", "x"}, {"controls", json::array()}, {"bindings", json::array()}};
    p["controls"].push_back({{"id", "t"}, {"type", "toggle"}, {"position", {0, -0.4, -0.4}}});
    p["controls"].push_back({{"id", "m"}, {"type", "mode_lever"}, {"position", {-0.38, -0.5, -0.37}}});
    p["bindings"] = {{{"channel", "t.flip"}, {"target", "key:G"}}, {{"channel", "m.pos_1"}, {"target", "key:H"}}};
    std::string free;
    for (const Finding& f : check_profile(p, types()))
        if (f.text.find("free:") != std::string::npos) free += f.text + ", ";
    CHECK(free.find("t.up") != std::string::npos);
    CHECK(free.find("m.pos_2") != std::string::npos);
    CHECK(free.find("m.enter_") == std::string::npos);
    CHECK(free.find("m.pos_6") == std::string::npos);
    CHECK(free.find("m.trigger") == std::string::npos);
}
