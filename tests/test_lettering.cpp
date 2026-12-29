#include <doctest.h>

#include "core/lettering.h"
#include "rig.h"

namespace {
float letters(const std::string& s) { return static_cast<float>(s.size()); }  // all as wide as they are high
}  // namespace

TEST_CASE("words are set as large as the place allows") {
    CHECK(set_into("", 10, 10, 5, letters).lines.empty());
    CHECK(set_into("   ", 10, 10, 5, letters).lines.empty());
    const auto one = set_into("ACE", 10, 10, 2, letters);
    CHECK(one.lines == std::vector<std::string>{"ACE"});
    CHECK(one.height == Approx(2));  // not larger than wanted
    const auto wide = set_into("COFFEE", 3, 10, 5, letters);
    CHECK(wide.height == Approx(0.5f));
    const auto two = set_into("BEST PILOT", 10, 4, 5, letters);
    CHECK(two.lines == std::vector<std::string>{"BEST", "PILOT"});
    CHECK(two.height == Approx(2));
    const auto low = set_into("BEST PILOT", 10, 1, 5, letters);
    CHECK(low.lines == std::vector<std::string>{"BEST PILOT"});
    const auto many = set_into("A B C D E F G H I J K L", 6, 6, 5, letters);
    CHECK(many.lines.size() == 3);
    for (const std::string& line : many.lines) CHECK(letters(line) * many.height < 6.01f);
}

TEST_CASE("a mug bears what the player writes on it, and a new one nothing") {
    Rig r;
    r.editor->add_new("coffee_mug", nullptr);
    const std::string id = r.editor->selected_id();
    CHECK(r.editor->sheet()->find(id)->label.empty());
    const auto written = [&] {
        Decoration d;
        r.cockpit->instances().back().control->decorate(d);
        return d.inscriptions;
    };
    CHECK(written().empty());
    r.editor->name_control(id, 0, "TOP GUN", true);
    REQUIRE(written().size() == 1);
    CHECK(written()[0].text == "TOP GUN");
    CHECK_FALSE(written()[0].on_bright);
    r.editor->set_setting(id, "color", {0.75, 0.35, 0.02});
    CHECK(written()[0].on_bright);
    CHECK(longest_name(behavior("loose"), 0) == 24);
    CHECK(longest_name(behavior("button"), 0) == 16);
}
