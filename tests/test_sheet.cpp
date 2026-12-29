// What the window shows of a profile, and what it changes.
#include "rig.h"

#include "editor/sheet.h"

namespace {
std::vector<std::filesystem::path> ready_profiles() {
    std::vector<std::filesystem::path> all;
    for (const char* folder : {"templates", "examples"})
        for (const auto& e : std::filesystem::recursive_directory_iterator(kRoot / folder))
            if (e.path().extension() == ".json") {
                const auto j = read_json(e.path());
                if (j.contains("version") && j.contains("controls")) all.push_back(e.path());
            }
    return all;
}
bool covers(const Figure& a, const Figure& b) { return a.x < b.right() - 1 && b.x < a.right() - 1 && a.y < b.bottom() - 1 && b.y < a.bottom() - 1; }
}  // namespace

TEST_CASE("every ready profile can be laid out flat without anything covering anything else") {
    const auto types = load_control_types(kRoot / "assets/controls");
    const auto files = ready_profiles();
    REQUIRE(files.size() > 15);
    for (const auto& file : files) {
        CAPTURE(file.string());
        const Profile p = parse_profile(read_json(file), types);
        const Cockpit cockpit(p, types);
        const auto sheet = make_sheet(p, cockpit);
        REQUIRE(sheet->controls.size() == p.controls.size());
        std::map<std::string, size_t> at;
        for (size_t n = 0; n < sheet->controls.size(); ++n) at[sheet->controls[n].id] = n;
        CHECK(at.size() == p.controls.size());
        for (const Sheet::Control& c : sheet->controls) {
            CAPTURE(c.id);
            CHECK(c.place.w > 20);
            CHECK(c.place.x > -1);
            CHECK(c.place.right() < sheet->width + 1);
            CHECK(c.place.bottom() < sheet->height + 1);
            const Placement& own = *find_control(p, c.id);
            for (const Sheet::Control& o : sheet->controls) {
                if (o.id == c.id || !covers(c.place, o.place)) continue;
                CAPTURE(o.id);
                const Placement& other = *find_control(p, o.id);
                const bool stands = own.panel == o.id || own.board == o.id, carries = other.panel == c.id || other.board == c.id;
                CHECK((stands || carries));
                if (stands) CHECK(at[o.id] < at[c.id]);  // drawn before
            }
        }
    }
}

TEST_CASE("the flat cockpit has the left on the left and the far panel above the desk") {
    Rig r;
    const auto sheet = r.editor->sheet();
    CHECK(sheet->find("throttle")->place.right() < sheet->find("stick")->place.x);
    const Sheet::Control& stick = *sheet->find("stick");
    const auto x = std::find_if(stick.lines.begin(), stick.lines.end(), [](const auto& l) { return l.channel == "stick.x"; });
    REQUIRE(x != stick.lines.end());
    REQUIRE(x->bound.size() == 1);
    CHECK(x->bound[0].target == "vjoy:1:axis:X");
    CHECK(x->bound[0].shown == "vJoy 1 axis X");
    CHECK(sheet->find("nobody") == nullptr);
}

TEST_CASE("the window changes the controls of the profile") {
    Rig r;
    Editor& e = *r.editor;
    CHECK_FALSE(e.can_undo());
    e.name_control("stick", 0, "A", true);
    e.name_control("stick", 0, "AB", false);
    CHECK(e.sheet()->find("stick")->label == "AB");
    e.undo();  // all that was typed
    CHECK(e.sheet()->find("stick")->label == "");
    CHECK_FALSE(e.unsaved());

    e.bind("stick.trigger", "", "key:Ctrl+G");
    CHECK(user_of(e.profile(), "key:Ctrl+G") == "stick.trigger");
    e.invert("stick.x", "");
    const auto inverted = [&] { return std::any_of(e.profile().bindings.begin(), e.profile().bindings.end(), [](const Binding& b) { return b.channel == "stick.x" && b.invert; }); };
    CHECK(inverted());
    e.undo();
    CHECK_FALSE(inverted());
    e.bind("stick.trigger", "", "");
    CHECK(user_of(e.profile(), "key:Ctrl+G").empty());
    e.bind("gone.trigger", "", "key:H");
    CHECK(user_of(e.profile(), "key:H").empty());

    e.set_setting("throttle", "mode", "two-sided");
    CHECK(r.control("throttle").params.at("mode") == "two-sided");
    const auto numbers = settings_of(behavior("stick"), e.sheet()->find("stick")->params, false);
    const auto number = std::find_if(numbers.begin(), numbers.end(), [](const Setting& s) { return s.choices.empty(); });
    REQUIRE(number != numbers.end());
    const float before = e.sheet()->find("stick")->params.value(number->key, number->low);
    e.step_setting("stick", number->key, before < number->high ? 1 : -1);
    CHECK(e.sheet()->find("stick")->params.at(number->key).get<float>() != Approx(before));
    e.step_setting("gone", number->key, 1);

    CHECK(e.sheet()->find("stick")->cover == "");
    e.set_cover("stick", "carbon");
    CHECK(e.sheet()->find("stick")->cover == "carbon");
    e.set_cover("stick", kHologram);
    CHECK(e.sheet()->find("stick")->cover == kHologram);
    e.set_cover("stick", "");
    CHECK_FALSE(r.control("stick").cover);
    const auto softness = [&] { return e.sheet()->find("stick")->tunables.at(0).first.response.curve; };
    const float usual = softness();
    e.set_response("stick", e.sheet()->find("stick")->tunables[0].first.key, "curve", 2.5f, true);
    CHECK(softness() == Approx(2.5f));
    e.reset_response("stick", e.sheet()->find("stick")->tunables[0].first.key);
    CHECK(softness() == Approx(usual));
    e.select("stick");
    CHECK(e.selected_id() == "stick");
    e.select("gone");
    CHECK(e.selected_id() == "");
}
