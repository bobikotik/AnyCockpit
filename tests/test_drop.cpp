// Carrying things over the flat cockpit of the window.
#include "rig.h"

#include "editor/catalogue.h"
#include "editor/drop.h"

namespace {
Model model_of(const Sheet& sheet, const std::string& type) {
    for (const ModelGroup& shelf : sheet.catalogue)
        for (const Model& m : shelf.models)
            if (m.type == type) return m;
    throw std::runtime_error("no " + type);
}
struct Bench : Rig {
    std::string panel;  // of 4 x 2 cells, and nothing on it
    Bench() {
        const Drop air = drop(model_of(*sheet(), "grid_panel"), "", 0, sheet()->height + 100);
        REQUIRE(air.to == Drop::To::Air);
        editor->add_new("grid_panel", &air);
        panel = editor->selected_id();
        editor->set_setting(panel, "columns", 4);
        editor->set_setting(panel, "rows", 2);
    }
    std::shared_ptr<const Sheet> sheet() const { return editor->sheet(); }
    Drop drop(const Model& m, const std::string& id, float x, float y) const { return drop_at(*sheet(), m, id, x, y); }
    // Over this cell of the panel.
    Drop over(const std::string& type, const std::string& id, int column, int row) const {
        const Figure f = sheet()->find(panel)->place;
        return drop(model_of(*sheet(), type), id, f.mid_x + (static_cast<float>(column) - 1.5f) * 100, f.mid_y + (static_cast<float>(row) - 0.5f) * 124);
    }
    std::string add(const std::string& type, const Drop& at) {
        editor->add_new(type, &at);
        return editor->selected_id();
    }
};
}  // namespace

TEST_CASE("the catalogue has every type once") {
    const auto types = load_control_types(kRoot / "assets/controls");
    std::set<std::string> all;
    size_t n = 0;
    for (const ModelGroup& shelf : catalogue(types))
        for (const Model& m : shelf.models) all.insert(m.type), ++n;
    CHECK(all.size() == types.size());
    CHECK(n == types.size());
}

TEST_CASE("a new control goes into the cell it is dropped on, and two of one size change places") {
    Bench b;
    const std::string first = b.add("button_round", b.over("button_round", "", 2, 1)), second = b.add("button_round", b.over("button_round", "", 0, 0));
    CHECK(b.control(first).panel == b.panel);
    CHECK((b.control(first).slot == Slot{2, 1}));
    CHECK((b.control(second).slot == Slot{0, 0}));
    CHECK_FALSE(b.editor->sheet()->find(first)->lines.at(0).bound.empty());

    CHECK(b.over("button_round", "", 0, 0).to == Drop::To::Nowhere);  // taken
    CHECK(b.over("button_round", "", 0, 0).shown.w > 0);              // but it is shown why
    CHECK(b.over("stick_basic", "", 1, 0).to == Drop::To::Nowhere);

    b.editor->move_to(first, b.over("button_round", first, 0, 0));
    CHECK((b.control(first).slot == Slot{0, 0}));
    CHECK((b.control(second).slot == Slot{2, 1}));
    b.editor->undo();
    CHECK((b.control(first).slot == Slot{2, 1}));
}

TEST_CASE("off the panel it stands on its own, turned to the player") {
    Bench b;
    const std::string id = b.add("button_round", b.over("button_round", "", 1, 1));
    const auto sheet = b.sheet();
    const Drop air = b.drop(model_of(*sheet, "button_round"), id, sheet->width + 200, 0);
    REQUIRE(air.to == Drop::To::Air);
    b.editor->move_to(id, air);
    const Placement& c = b.control(id);
    CHECK(c.panel.empty());
    CHECK(c.pose.p.x > 0);
    CHECK(length(c.pose.p) < 0.8f);
    CHECK(dot(c.pose.rotate({0, 1, 0}), c.pose.p * -1.0f) > 0);  // its face to the eyes
    // From now on only the headset moves it, but it can go back.
    CHECK(b.drop(model_of(*sheet, "button_round"), id, 0, b.sheet()->height + 300).to == Drop::To::Nowhere);
    CHECK(movable(*b.sheet(), *b.sheet()->find(id)));
    b.editor->move_to(id, b.over("button_round", id, 3, 0));
    CHECK((b.control(id).slot == Slot{3, 0}));
}

TEST_CASE("a panel is joined to the edge it is dropped near, a free one takes anything anywhere") {
    Bench b;
    const Figure f = b.sheet()->find(b.panel)->place;
    const std::string side = b.add("grid_panel", b.drop(model_of(*b.sheet(), "grid_panel"), "", f.mid_x + 180, f.mid_y));
    CHECK(b.control(side).board == b.panel);
    CHECK(b.control(side).mount.edge == Edge::Right);
    const auto sheet = b.sheet();
    CHECK(sheet->find(side)->place.x > sheet->find(b.panel)->place.x);
    CHECK_FALSE(movable(*sheet, *sheet->find(side)));

    b.editor->set_setting(b.panel, "layout", "free");
    const Figure g = b.sheet()->find(b.panel)->place;
    const std::string stick = b.add("stick_basic", b.drop(model_of(*sheet, "stick_basic"), "", g.mid_x - 200, g.mid_y + 100));
    CHECK(b.control(stick).board == b.panel);
    CHECK(b.control(stick).mount.x == Approx(-0.1f));
    CHECK(b.control(stick).mount.z == Approx(0.05f));
}

TEST_CASE("everything in the catalogue can be dropped, copied and deleted") {
    Bench b;
    const auto start = b.editor->profile().controls.size();
    for (const ModelGroup& shelf : b.sheet()->catalogue)
        for (const Model& m : shelf.models) {
            CAPTURE(m.type);
            const std::string id = b.add(m.type, b.drop(m, "", -200, 50));
            REQUIRE(b.editor->profile().controls.size() == start + 1);
            CHECK(b.sheet()->find(id) != nullptr);
            b.editor->copy(id);
            CHECK(b.editor->profile().controls.size() == start + 2);
            b.editor->erase(b.editor->selected_id());
            b.editor->erase(id);
            REQUIRE(b.editor->profile().controls.size() == start);
        }
    b.editor->erase("gone");
    CHECK(b.editor->profile().controls.size() == start);
}
