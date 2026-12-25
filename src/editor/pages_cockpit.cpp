// The tab "Cockpit".
#include "editor/editor.h"

#include <algorithm>

#include "controls/control.h"
#include "core/grid.h"
#include "core/language.h"
#include "editor/changes.h"
#include "editor/layout.h"

namespace anycockpit {

void Editor::main_page() {
    header("AnyCockpit: " + profile_.name + (unsaved_ ? " *" : ""));
    const bool editing = cockpit_.editing();
    menu_.button(2, 0, 12, editing ? tr("Arranging is on: the grip moves controls") : tr("Arrange controls"), [this, editing] { cockpit_.set_editing(!editing); }, editing);
    menu_.button(3, 0, 12, tr("Snap to 5 mm, 5°"), [this] {
        snap_ = !snap_;
        cockpit_.set_snap(snap_);
    }, snap_);
    menu_.button(5, 0, 12, tr("Add a control"), [this] { go(Page::Add); });
    menu_.button(6, 0, 12, tr("All controls: {}", std::to_string(profile_.controls.size())), [this] { go(Page::Controls); });
    menu_.button(8, 0, 12, tr("Put the cockpit in front of me"), [this] { recentre_ = true; });
}

// All of them: every panel is a line of its own, and what stands on it follows as it stands there.
void Editor::controls_list() {
    const auto entry = [this](size_t i, const std::string& text) {
        return Entry{text, [this, i] { cockpit_.select(static_cast<int>(i)); go(Page::Control); }, static_cast<int>(i) == cockpit_.selected()};
    };
    const auto label = [](const Placement& p) { return p.params.value("label", ""); };
    struct Line { bool title; std::vector<Entry> entries; };
    std::vector<Line> lines;
    const auto add = [&](const std::string& panel) {
        std::vector<size_t> on;
        for (size_t i = 0; i < profile_.controls.size(); ++i)
            if (profile_.controls[i].panel == panel && !is_grid(cockpit_.types().at(profile_.controls[i].type))) on.push_back(i);
        if (!panel.empty())
            std::sort(on.begin(), on.end(), [&](size_t a, size_t b) {
                const Slot p = profile_.controls[a].slot, q = profile_.controls[b].slot;
                return std::pair(p.row, p.column) < std::pair(q.row, q.column);
            });
        for (size_t k = 0; k < on.size(); ++k) {
            const Placement& p = profile_.controls[on[k]];
            if (k % 2 == 0) lines.push_back({false, {}});
            lines.back().entries.push_back(entry(on[k], panel.empty() || label(p).empty() ? display_name(p) : label(p)));
        }
    };
    add("");
    for (size_t i = 0; i < profile_.controls.size(); ++i) {
        const Placement& p = profile_.controls[i];
        if (!is_grid(cockpit_.types().at(p.type))) continue;
        lines.push_back({true, {entry(i, tr("Panel {}", label(p).empty() ? p.id : label(p)))}});
        add(p.id);
    }
    const int total = static_cast<int>(lines.size()), top = menu_.scrollbar(kFirstRow, kRows, total);
    const float width = total > kRows ? Menu::kBar : 12.0f;
    for (int row = 0; row < std::min(kRows, total - top); ++row) {
        const Line& line = lines[static_cast<size_t>(top + row)];
        for (size_t k = 0; k < line.entries.size(); ++k) {
            const float from = line.title ? 0 : 0.6f, part = line.title ? width : (width - from) / 2, x = from + part * static_cast<float>(k);
            menu_.button(kFirstRow + row, x, x + part, line.entries[k].text, line.entries[k].action, line.entries[k].active,
                         line.title ? std::optional(Vec3{0.24f, 0.25f, 0.27f}) : std::nullopt);
        }
    }
}

void Editor::add_page() {
    if (filling_.empty()) header(tr("Add a control"), Page::Main);
    else header(tr("Free cells: {}", std::to_string(free_cells(profile_, filling_, cockpit_.types()))), Page::Control);
    std::vector<Group> all{{tr("Sticks and wheels"), {}}, {tr("For panels"), {}}, {tr("Panels and keys"), {}}};  // Behavior::Shelf
    for (const Behavior& b : behaviors())
        for (const auto& [id, type] : cockpit_.types()) {
            if (type.behavior != b.name || (!filling_.empty() && is_grid(type))) continue;
            const Cells size = type.cells;
            const std::string cells = filling_.empty() || size.columns * size.rows == 1 ? "" : " " + std::to_string(size.columns) + "×" + std::to_string(size.rows);
            all[static_cast<size_t>(b.shelf)].entries.push_back({tr(type.name) + cells,
                filling_.empty() || has_room(profile_, filling_, type, cockpit_.types()) ? Menu::Action([this, id = id] { add_control(id, filling_); }) : nullptr});
        }
    // What does not fit at once comes last: on a panel the sticks, otherwise what goes on one.
    if (filling_.empty()) std::swap(all[1], all[2]);
    else std::rotate(all.begin(), all.begin() + 1, all.end());
    add_groups(menu_, all, kFirstRow, kRows);
}

}  // namespace anycockpit
